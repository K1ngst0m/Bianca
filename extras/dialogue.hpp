#pragma once
#include "container.hpp"
#include "korean.hpp"
#include <set>
#include <utility>

namespace extras {
inline std::u32string decode(std::string_view input) {
    std::u32string out;
    for (size_t n = 0; n < input.size();) {
        uint32_t u = uint8_t(input[n++]);
        if (u >= 128) {
            require(u >= 0xc2 && u < 0xf5, "Invalid UTF-8.");
            unsigned follow = u < 0xe0 ? 1 : u < 0xf0 ? 2 : 3;
            u &= 0x3f >> follow;
            for (unsigned j = 0; j < follow; ++j) {
                require(n < input.size() && (input[n] & 0xc0) == 0x80, "Truncated UTF-8.");
                u = u << 6 | (input[n++] & 63);
            }
            require(u >= (follow == 1 ? 128u : follow == 2 ? 2048u : 65536u) &&
                    !(0xd800 <= u && u < 0xe000) && u <= 0x10ffff, "Invalid Unicode scalar.");
        }
        out.push_back(char32_t(u));
    }
    return out;
}

inline void replace(std::string &text, std::string_view token, std::string_view value = {}) {
    for (size_t at = 0; (at = text.find(token, at)) != std::string::npos; at += value.size())
        text.replace(at, token.size(), value);
}

// Resolve script alternatives before the field encoder sees user-visible text.
inline void fork(std::string &text, std::string_view start, std::string_view middle, bool second) {
    for (auto at = text.find(start); at != std::string::npos; at = text.find(start, at)) {
        size_t pos = text.find(middle, at + start.size());
        if (pos == std::string::npos)
            break;
        auto end = text.find("%Z", pos + middle.size());
        if (end == std::string::npos || text.find('\n', at) < end)
            break;
        auto left = second ? pos + middle.size() : at + start.size();
        text.replace(at, end + 2 - at, text.substr(left, (second ? end : pos) - left));
    }
}
inline std::u32string clean(std::string str) {
    int i = 1;
    for (auto id : {"000090", "001240", "001250", "001210", "001230", "001260", "000100"})
        replace(str, std::string("%a") + id, std::string(1, char(i++)));
    fork(str, "%A1260%X", "%Z%C1260%X", true);
    replace(str, "%0");
    replace(str, "@c0@");
    replace(str, "\r");
    replace(str, "\n\t");
    std::u32string out;
    bool space = false;
    for (auto c : decode(str)) {
        if (c >= 0x24d7 && c <= 0x24db)
            continue;
        if (c == '\t' || c == '\n' || c == ' ' || c == 0x3000) {
            space = true;
            continue;
        }
        if (space && !out.empty())
            out += ' ';
        space = false;
        out += c == 0x24c6 ? '?' : c == 0x24c7 ? '!' : c;
    }
    return out;
}

inline void fieldText(std::string &source, bool japanese, bool spanish = false) {
    fork(source, "%O0960%X", "%Y", false);
    for (auto code : {"%3", "%4", "\u3222"})
        replace(source, code);
    replace(source, "%a000120", "%a000090");
    if (japanese) {
        // Readings for characters outside the field renderer's repertoire.
        replace(source, "\u81ea\u6162", "\u3058\u307e\u3093");
        replace(source, "\u670d\u5f93", "\u3075\u304f\u3058\u3085\u3046");
        replace(source, "\u5feb\u9069", "\u304b\u3044\u3066\u304d");
        replace(source, "\u5c3d", "\u3064");
        replace(source, "\u72ed", "\u305b\u307e");
        replace(source, "\u72d9", "\u306d\u3089");
    } else if (!spanish) {
        replace(source, "\u00e0", "a");
        replace(source, "\u00e1", "a");
        replace(source, "\u00e9", "e");
        replace(source, "\u00ed", "i");
        replace(source, "\u00f1", "n");
        replace(source, "\u00f3", "o");
    }
}

struct Page {
    std::u32string speaker, line;
    static Page parse(std::string source) {
        if (source.starts_with("@a"))
            source.erase(0, 2);
        auto sep = source.find("@b");
        auto tag = source.substr(0, sep);
        std::string body = sep == std::string::npos ? "" : source.substr(sep + 2);
        if (auto quote = body.find("\u300c"); tag.empty() && quote != std::string::npos) {
            tag = body.substr(0, quote);
            body.erase(0, quote + 3);
        }
        return {clean(tag), clean(body)};
    }
    // The Korean patch names every speaker before a colon on the first row.
    static Page korean(std::string source, bool story) {
        if (source.starts_with("@a"))
            source.erase(0, 2);
        if (source.starts_with("@b"))
            source.erase(0, 2);
        replace(source, "%a000180", "%a000090");
        for (auto &[from, to] : korean::names)
            replace(source, from, to);
        if (story)
            for (auto &[from, to] : korean::words)
                replace(source, from, to);
        std::string tag;
        const auto row = source.substr(0, source.find('\n'));
        if (auto colon = row.find(':'); colon != std::string::npos && colon <= 48) {
            tag = row.substr(0, colon);
            source.erase(0, colon + 1);
            if (tag == "*")
                tag = "\uff0a";
            while (tag.ends_with(' '))
                tag.pop_back();
        }
        return {clean(tag), korean::compose(clean(source))};
    }
};

using Script = std::map<uint32_t, Page>;
enum class Edition { english, japanese, spanish, korean };
inline Script script(const Blocks &messages, const Rules &rules, Edition edition) {
    const bool japanese = edition == Edition::japanese, spanish = edition == Edition::spanish;
    const bool korean = edition == Edition::korean;
    std::set<uint32_t> keys{
        184, 187, 201, 202, 203, 261, 264, 266, 267, 11426, 11428, 11429, 11430, 11432, 11434, 11435,
        11436, 11438, 11439, 11442, 11443, 11444, 11446, 11447, 11449,
        11450, 11451, 11453, 11454, 11456, 11458, 11459
    };
    static constexpr std::pair<int, int> family[] = {
        {9370, 9380}, {9820, 9899}, {10110, 10119}, {10322, 10390}, {11413, 11423}, {11460, 11499},
        {11645, 11650}, {12024, 12025}, {12337, 12339}, {12590, 12594},
        {14780, 14799}, {15080, 15110}, {15224, 15246}, {15894, 15980}, {16260, 16268},
        {16540, 16598}, {16883, 16932}, {24244, 24244}, {24330, 24404}, {25866, 25900}, {27070, 27079},
        {27163, 27172}, {27330, 27391}, {40000, 40240}
    };
    std::set<uint32_t> field;
    for (auto [start, end] : family)
        for (int i = start; i <= end; ++i)
            if (messages.contains(i))
                field.insert(i);
    keys.insert(field.begin(), field.end());

    std::set<uint32_t> starts(rules.heads.begin(), rules.heads.end());
    // The field scenes also borrow the replies of the third bride.
    std::set<uint32_t> story(rules.brides);
    for (auto first : starts) {
        keys.insert(first);
        for (auto i = first + 1; messages.contains(i) && !starts.contains(i); ++i) {
            require(i - first < 12, "Invalid topic boundary.");
            keys.insert(i);
            if (rules.brides.contains(first))
                story.insert(i);
        }
    }
    Script pages;
    for (auto id : keys) {
        std::string s(text(messages.at(id)));
        if (spanish) {
            // One participant per conversation. Resolve plural alternatives
            // before converting the remaining named-actor placeholders.
            fork(s, "%H0860%X", "%Y", false);
            fork(s, "%R0000%X", "%Y", true);
            replace(s, "%1");
            replace(s, "\u24d3", ";");
            replace(s, "\u24d5", "\u201c");
            replace(s, "\u24d6", "\u201d");
        }
        if (field.contains(id))
            fieldText(s, japanese, spanish);
        pages.emplace(id, korean ? Page::korean(std::move(s), id < 500000 || story.contains(id))
                                 : Page::parse(std::move(s)));
    }
    return pages;
}
} // namespace extras
