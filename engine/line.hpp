#pragma once
#include "field.hpp"
#include <string>
#include <vector>

namespace bianca {
enum class Source { unknown, scenario, system, battle, generated };
struct Page {
    Source source{};
    uint32_t message{};
    unsigned page{}; // zero-based within the original message, not a row on screen
    bool operator==(const Page &) const = default;
};

// Header views borrow the input page. Script tokens and printed names
// are separate so a save-dependent placeholder never becomes a label.
struct SpeakerHeader {
    enum class Token { none, hero, son, daughter, spouse, sabrecat, twins };
    std::string_view tag, label;
    bool anonymous{}, inferred{}, notice{};
    Token token{};
    static SpeakerHeader parse(std::string_view text, std::string_view lang) {
        SpeakerHeader out;
        if ((lang == "en" || lang == "es" || lang == "it") && text.starts_with('['))
            text.remove_prefix(1);
        if (!text.starts_with('@') || text.find('@', 1) != 3)
            return out;
        auto tag = text.substr(1, 2);
        if (tag != "\x92\x6a" && tag != "\x8f\x97")
            return out;
        out.tag = tag;
        text.remove_prefix(4);
        if (text.starts_with("@FS17@"))
            text.remove_prefix(6);
        if (text.starts_with("@\x8a\x67@"))
            text.remove_prefix(4);
        // Some editions omit the opening quote after the anonymous marker.
        if (text.starts_with("\x81\x96") || text.starts_with('*')) {
            out.anonymous = true;
            return out;
        }
        // The Arabic patch stores its lines in visual order. Locate the label
        // before shaping, without reversing or transcoding the page.
        const auto top = text.substr(0, text.find('\n'));
        std::string_view name;
        if (lang == "ar") {
            if (top.ends_with("\x81\x96") || top.ends_with("\x81\x96@") || top.ends_with("\x81\x96@FS17@") ||
                top.ends_with("\x81\x96@\x8a\x67@")) {
                out.anonymous = true;
                return out;
            }
            if (auto delim = top.rfind("\x81\x46"); delim != top.npos)
                name = top.substr(delim + 2);
        }
        if (top.starts_with("@\x8e\x71@\xa2") || top.starts_with("@\x96\xba@\x81\x96"))
            name = top.substr(0, 4);
        if (name.empty()) {
            auto delim = (lang == "en" || lang == "es" || lang == "it") ? top.find(": ") : top.find("\x81\x75");
            if (delim == top.npos)
                return out;
            name = top.substr(0, delim);
        }
        if (name.empty() || name.size() > 40)
            return out;
        if ((lang == "en" || lang == "es" || lang == "it") && name.starts_with("@\x8e\x71@ ") && name.ends_with("@\x96\xba@"))
            out.token = Token::twins;
        else if (name == "@\x8e\x71@")
            out.token = Token::son;
        else if (name == "@\x96\xba@")
            out.token = Token::daughter;
        else if (name == "@\x8e\xe5@")
            out.token = Token::hero;
        else if (name == "@\x8d\xc8@")
            out.token = Token::spouse;
        else if (name == "@\x95\x5e@")
            out.token = Token::sabrecat;
        else {
            // 0x40 can also be the second byte of a double-byte glyph.
            for (size_t i = 0; i < name.size(); ++i) {
                unsigned b = uint8_t(name[i]);
                if (b == '@')
                    return out;
                if ((b >= 0x81 && b <= 0x9f) || (b >= 0xe0 && b <= 0xfc)) {
                    if (++i >= name.size())
                        return out;
                    auto trail = uint8_t(name[i]);
                    if (trail < 0x40 || trail == 0x7f || trail > 0xfc)
                        return out;
                }
            }
            out.label = name;
        }
        return out;
    }
    // Page-scoped exceptions only. Translation controls can omit the
    // delimiter, and a name in the body need not address the speaker.
    static SpeakerHeader read(std::string_view text, std::string_view lang, std::string_view scene,
                              Page key) {
        auto out = parse(text, lang);
        if (key.source != Source::scenario || key.page != 0 || out.tag.empty() || out.token != Token::none ||
            !out.label.empty())
            return out;
        auto id = key.message;
        if (scene == "cdf3b" && id == 1060008) {
            out.anonymous = false;
            out.notice = true;
        } else if (!out.anonymous) {
            if (lang == "zh" && scene == "xdb1" && id == 533065 && text.substr(4).starts_with("@\x96\xba@"))
                out.token = Token::daughter;
            if (lang == "ar" && scene == "world" && id == 526502 && text.find("@\x8e\x71@") != text.npos)
                out.token = Token::son;
            if (lang == "ar" &&
                ((scene == "mdc1f1" && (id == 3029 || id == 3197)) ||
                 (scene == "mgkf2" && (id == 5452 || id == 19180)) || (scene == "mgyf1" && id == 5328)))
                out.anonymous = true;
            out.inferred = out.anonymous || out.token != Token::none;
        }
        return out;
    }
};

enum class Attribution { unknown, label, memberName, contact, scenario, placeholder, templateName };
struct Speaker {
    Attribution basis{};
    std::string_view label;
    std::optional<Identity> member;
    std::optional<unsigned> actor;
};
struct Line {
    Stamp stamp;
    const Session *session{};
    Page key;
    unsigned pages{};
    std::string_view script, voiceTag;
    bool anonymous{};
    Speaker speaker;
    // The participant in an interaction need not be the speaker.
    std::optional<unsigned> contact;
};

// Session-local overrides for a verified script. Scope a rule to an edition,
// scene and page. Do not carry field indices across a map load.
class Speakers {
    struct Binding {
        std::string disc, map;
        Page key;
        uint32_t character;
    };
    std::vector<Binding> rules;

  public:
    bool bind(std::string_view disc, std::string_view map, Page key, uint32_t character) {
        if (disc.empty() || key.source == Source::unknown || key.source == Source::generated ||
            (key.source == Source::scenario && map.empty()))
            return false;
        for (const auto &r : rules)
            if (r.disc == disc && r.map == map && r.key == key)
                return false;
        rules.push_back({std::string(disc), std::string(map), key, character});
        return true;
    }
    std::optional<uint32_t> character(const Session &session, const Line &line) const {
        const auto &v = session.view();
        if (line.session != &session || !line.stamp.generation || v.stamp != line.stamp)
            return {};
        for (const auto &r : rules)
            if (r.disc == session.disc() && r.map == v.map && r.key == line.key)
                return r.character;
        if (line.speaker.member)
            return line.speaker.member->character;
        return {};
    }
};
} // namespace bianca
