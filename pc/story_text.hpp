#pragma once
#include "cartridge.hpp"
#include "story_english.hpp"
#include "../engine/translation.hpp"
#include <cstdlib>
#include <cstring>

namespace companions::story {
struct Range { unsigned first, target, count; };
inline unsigned target(unsigned id) {
    static constexpr Range ranges[]{
#include "story_ranges.inc"
    };
    const auto *end = std::upper_bound(std::begin(ranges), std::end(ranges), id,
        [](unsigned n, const Range &row) { return n < row.first; });
    if (end == ranges) return 0;
    auto &r = end[-1];
    return id - r.first < r.count ? r.target + id - r.first : 0;
}
struct Words {
    std::map<unsigned, std::string> table;
    bool read(std::istream &input) {
        char magic[8];
        uint32_t count{};
        if (!input.read(magic, 8) || std::string_view(magic, 8) != "B5WORDS1" ||
            !input.read(reinterpret_cast<char *>(&count), 4) || count != 29248) return false;
        std::map<unsigned, std::string> pending;
        unsigned previous = 0, available = 8 << 20;
        while (count--) {
            uint32_t id{};
            uint16_t n{};
            if (!input.read(reinterpret_cast<char *>(&id), 4) ||
                !input.read(reinterpret_cast<char *>(&n), 2) || id <= previous ||
                n > 4096 || n > available) return false;
            previous = id;
            available -= n;
            auto &text = pending[id];
            text.resize(n);
            if (!input.read(text.data(), n) || text.find('\0') != text.npos) return false;
        }
        if (input.peek() != EOF) return false;
        table.swap(pending);
        return true;
    }
    static void replace(std::string &s, std::string_view a, std::string_view b) {
        for (size_t i = 0; (i = s.find(a, i)) != s.npos; i += b.size()) s.replace(i, a.size(), b);
    }
    // Bind local menu arguments only at matching system message IDs.
    // The JP cartridge and the disc use the same argument order here;
    // the translated page may reorder, repeat or omit the arguments.
    static void arguments(std::string &s, std::string_view source, unsigned id) {
        struct Binding { unsigned first, count, parameter, slot; };
        static constexpr Binding slots[]{
#include "story_arguments.inc"
        };
        if (id < slots[0].first || s.find("%a") == s.npos) return;
        for (auto b : slots) {
            if (b.first > id) break;
            if (id - b.first >= b.count) continue;
            char command[] = "@W1@";
            command[2] = char('0'+b.slot);
            if (source.find(command) == source.npos) continue;
            for (auto i = s.find("%a"); i != s.npos; i = s.find("%a",i+1)) {
                if (s.size()-i < 8) break;
                unsigned value = 0;
                for (auto c : std::string_view(s).substr(i+2,6)) {
                    if (c < '0' || c > '9') return;
                    value = value*10+unsigned(c-'0');
                }
                if (value%10000 == b.parameter) s.replace(i,8,command);
            }
        }
    }
    // The PS2 does not supply the cartridge's grammatical gender for each
    // argument. Recognize complete, equivalent variants only. Never choose
    // an arbitrary arm of a conditional or interpret its contents as code.
    static void neutralForms(std::string &s) {
        if (s.find("%A") == s.npos) return;
        static constexpr std::pair<std::string_view, std::string_view> forms[]{
            {"%A0010%Xhis%Z%B0010%Xher%Z%C0010%Xits%Z", "their"},
            {"%A0010%Xhimself%Z%B0010%Xherself%Z%C0010%Xitself%Z", "themselves"},
            {"%A0120%Xhis%Z%B0120%Xher%Z%C0120%Xits%Z", "their"},
            {"%A0110%Xhim%Z%B0110%Xher%Zself", "themselves"},
            {"%A0110%Xhim%Z%B0110%Xher%Z", "them"},
            {"%A0110%Xhis%Z%B0110%Xher%Z", "their"},
            // Keep the third-person singular verb following a subject.
            {"%A0110%Xhe%Z%B0110%Xshe%Z", "the leader"},
            {"%A0110%XHe%Z%B0110%XShe%Z", "The leader"},
            {"%A0110%Xsir%Z%B0110%Xma'am%Z", "friend"},
            {"%A0110%Xsir%Z%B0110%Xmiss%Z", "friend"},
            {"%A0110%Xsir%Z%B0110%Xmadam%Z", "friend"},
            {"%A0110%Xsir%Z%B0110%Xlady%Z", "friend"},
            {"%A0110%Xmister%Z%B0110%Xlady%Z", "friend"},
            {"%A0110%Xman%Z%B0110%Xlady%Z", "person"},
            {"%A0110%Xbloke%Z%B0110%Xperson%Z", "person"},
        };
        for (auto [token, value] : forms) replace(s,token,value);
    }
    // The cartridge can select text, never introduce an interpreter command.
    static std::string format(std::string s, std::string_view source, bool jp, unsigned party = 0, bool heroFirst = false, unsigned id = 0) {
        if (!s.starts_with("@a") || !s.ends_with("@c0@")) return {};
        s = s.substr(2, s.size() - 6);
        auto split = s.find("@b");
        if (split == s.npos) return {};
        s.replace(split, 2, split ? ": " : "");
        if (s.starts_with("*: ")) s.erase(0, 3);
        if (s.find_first_of("@[]") != s.npos) return {};
        // These alternatives refer to the number of visible party members
        // and to the person leading them. Unknown predicates stay native.
        for (auto token : {"%H0860%X", "%O0960%X"}) {
            const std::string_view condition(token);
            for (size_t i; (i = s.find(condition)) != s.npos;) {
                if (!party || party > 4) return {};
                auto start = i + condition.size(), mid = s.find("%Y",start), stop = s.find("%Z",start);
                if (mid >= stop || stop == s.npos || s.find("%X",start) < stop) return {};
                bool first = condition[1] == 'H' ? party == 1 : heroFirst;
                auto value = first ? s.substr(start,mid-start) : s.substr(mid+2,stop-mid-2);
                s.replace(i,stop+2-i,value);
            }
        }
        neutralForms(s);
        // Stylised lettering on the DS uses Cyrillic lookalikes.
        for (auto [letter,plain] : {std::pair{"\u0437","e"},{"\u0444","o"},{"\u044f","r"},{"\u0434","a"},
                 {"\u0438","n"},{"\u043c","m"},{"\u0447","y"},{"\u043d","h"},{"\u0448","w"},{"\u0446","u"},
                 {"\u0418","N"},{"\u0427","Y"},{"\u0426","U"},{"\u00ea","e"}}) replace(s,letter,plain);
        for (auto control : {"%0","%1","%3","%4","\u3222","\u3223"}) replace(s, control, " ");
        for (auto c : {"\u24d7","\u24d8","\u24d9","\u24da","\u24db"}) replace(s, c, "\"");
        replace(s, "\u24c6", "?");
        replace(s, "\u24c7", "!");
        for (auto [a,b] : {std::pair{"\u00e1","a"},{"\u00e0","a"},{"\u00e9","e"},{"\u00ed","i"},
                           {"\u00f1","n"},{"\u00f3","o"},{"\u00f8","o"},{"\u00fa","u"}}) replace(s,a,b);
        arguments(s,source,id);
        for (auto [a,b] : {std::pair{"%a000090","@\x8e\xe5@"},{"%a000120","@\x90\xe6@"},
                           {"%a001240","@\x8e\x71@"},{"%a001250","@\x96\xba@"},
                           {"%a001210","@\x95\x5e@"},{"%a001230","@\x8d\xc8@"}})
            replace(s,a,b);
        if (s.find('%') != s.npos) return {};
        if (source.starts_with("[")) source.remove_prefix(1);
        std::string tag;
        if (source.starts_with("@\x92\x6a@") || source.starts_with("@\x8f\x97@")) {
            tag = source.substr(0,4);
            source.remove_prefix(4);
        }
        // Preserve the delivery mode. Leave timed sound, speed, item
        // and layout opcodes to the disc interpreter when alignment is unknown.
        if (source.starts_with("@\x92\xe1@")) {
            tag += source.substr(0,4);
            source.remove_prefix(4);
        }
        if (source.starts_with("@ME\x81\x96@")) {
            tag += source.substr(0,6);
            source.remove_prefix(6);
        }
        while (!source.empty()) {
            unsigned char lead = source.front();
            source.remove_prefix(1);
            if ((lead >= 0x81 && lead <= 0x9f) || (lead >= 0xe0 && lead <= 0xfc)) {
                if (source.empty()) return {};
                source.remove_prefix(1);
                continue;
            }
            if (lead != '@') continue;
            auto key = source.substr(0,3);
            if ((key.size() == 3 && key[0] == 'W' && key[1] >= '1' && key[1] <= '5' && key[2] == '@') ||
                key == "\x91\xdc@") {
                source.remove_prefix(3);
                continue;
            }
            if (key != "\x8e\xe5@" && key != "\x90\xe6@" && key != "\x8e\x71@" &&
                key != "\x96\xba@" && key != "\x95\x5e@" && key != "\x8d\xc8@") return {};
            source.remove_prefix(3);
        }
        return encode(s, tag, jp);
    }

    static std::string encode(std::string_view s, std::string_view tag, bool jp) {
        std::string line;
        int width = 0, word = 0;
        bool blank = false;
        std::string buffer;
        auto flush = [&]() {
            if (buffer.empty()) return;
            if (jp && width && width + 1 + word > 34) {
                line += '\n';
                width = 0;
            }
            if (blank && width) { line += ' '; ++width; }
            line += buffer;
            width += word;
            word = 0;
            buffer.clear();
            blank = true;
        };
        for (size_t i = 0; i < s.size();) {
            unsigned char c = s[i++];
            if (c == '@') {
                auto end = s.find('@', i);
                if (end == s.npos || end == i) return {};
                auto key = s.substr(i,end-i);
                buffer.append(s.substr(i-1,end-i+2));
                i = end+1;
                if (key.starts_with("I")) word += 18;
                else if (!Supplement::parameter(key).empty() || key.starts_with("WK")) word += 8;
            } else if (c == ' ' || c == '\n' || c == '\t' || c == '\r') flush();
            else if (c < 32 || c > 126) return {};
            else {
                if (jp) {
                    switch(c) {
                    case '!': buffer += "\x81\x49"; break;
                    case '?': buffer += "\x81\x48"; break;
                    case '.': buffer += "\x81\x44"; break;
                    case ',': buffer += "\x81\x41"; break;
                    case '\'': buffer += "\x81\x66"; break;
                    default: buffer += char(c); break;
                    }
                } else buffer += char(c);
                ++word;
            }
        }
        flush();
        if (line.empty() || line.size() > 900) return {};
        return (jp ? "" : "[") + std::string(tag) + line;
    }

    enum class Origin { disc, cartridge, supplement, inventory };
    struct Decision {
        Origin origin;
        std::string line;
    };
    Decision resolvePage(unsigned id, std::string_view source, bool jp, unsigned party, bool heroFirst,
                         bool continuation) const {
        if (auto it = table.find(target(id)); !continuation && it != table.end()) {
            auto line = format(it->second, source, jp, party, heroFirst, id);
            if (!line.empty()) return {Origin::cartridge, std::move(line)};
        }
        auto pattern = Supplement::lookup(id,jp,source,continuation);
        if (!pattern.empty()) {
            std::string prefix;
            auto body = Supplement::bind(source,pattern,jp,prefix);
            auto line = encode(body,prefix,jp);
            if (!line.empty()) return {Origin::supplement, std::move(line)};
        }
        return {Origin::disc, {}};
    }
    // The game expects all pages in one block, with embedded NULs. Either
    // replace the entire block or leave the original page cursor intact.
    Decision resolve(unsigned id, std::string_view source, bool jp, unsigned party, bool heroFirst) const {
        if (characterInventory(id)) return {Origin::inventory, {}};
        if (table.empty()) return {Origin::disc, {}};
        Decision result{Origin::cartridge, {}};
        for (;;) {
            auto end = source.find('\0');
            auto part = resolvePage(id,source.substr(0,end),jp,party,heroFirst,!result.line.empty());
            if (part.line.empty()) return {Origin::disc, {}};
            if (part.origin == Origin::supplement) result.origin = part.origin;
            if (!result.line.empty()) result.line += '\0';
            result.line += part.line;
            if (result.line.size() > 990) return {Origin::disc, {}};
            if (end == source.npos) return result;
            source.remove_prefix(end+1);
        }
    }
};
// Guest events arrive already localized. On a Japanese disc the interpreter
// still needs explicit breaks and native punctuation, just like disc dialogue.
inline std::string guestLine(std::string line) {
    // The English patch consumes '[' as markup. The Japanese game would
    // draw it as an extra tile to the left of the window.
    if (line.starts_with("[")) line.erase(0, 1);
    std::string_view body(line);
    if (body.starts_with("@\x92\x6a@") || body.starts_with("@\x8f\x97@")) body.remove_prefix(4);
    if (body.starts_with("\x81\x96")) body.remove_prefix(2);
    auto encoded = Words::encode(body, std::string_view(line).substr(0, line.size() - body.size()), true);
    return encoded.empty() ? line : encoded;
}
inline bool enabled() {
    static const bool active = ps2::os::env("BIANCA_TRANSLATION") == "ds-en";
    return active;
}
inline const Words &words() {
    static const Words words = [] {
        Words result;
        std::ifstream data(companionFolder() / "en.bwords", std::ios::binary);
        if (!result.read(data)) std::fprintf(stderr, "[text] Cannot read DS English. Keeping disc text.\n");
        return result;
    }();
    return words;
}
} // namespace companions::story

extern "C" unsigned dq5_words(unsigned char *ram, unsigned row) {
    using namespace companions::story;
    if (!enabled()) return row;
    static const bool trace = std::getenv("BIANCA_TEXT_TRACE") != nullptr;
    unsigned messageId = 0;
    const char *reason = "unmapped";
    const auto result = bianca::detail::translation::message(ram, row,
        [&](unsigned id, const auto &source, unsigned party, bool heroFirst) -> std::string {
            auto key = target(id);
            messageId = id;
            if (trace) std::fprintf(stderr, "[text] lookup %u -> %u\n", id, key);
            static const bool jp = ps2::os::env("DQ5_LANGUAGE") == "ja";
            auto decision = words().resolve(id,source,jp,party,heroFirst);
            if (trace && decision.origin == Words::Origin::supplement)
                std::fprintf(stderr, "[text] supplement %u\n", id);
            reason = decision.origin == Words::Origin::inventory ? "font-inventory" :
                     decision.line.empty() ? (key ? "format" : "unmapped") : "buffer";
            return std::move(decision.line);
        });
    if (trace && messageId) {
        if (result != row) std::fprintf(stderr, "[text] rendered %u\n", messageId);
        else std::fprintf(stderr, "[text] fallback %u %s\n", messageId, reason);
    }
    return result;
}
