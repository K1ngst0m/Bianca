#pragma once
#include "ps2/os.hpp"
#include "replies.hpp"
#include <algorithm>
#include <array>
#include <set>
#include "companion_text.hpp"
#include "korean_text.hpp"
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <memory>
#include <string_view>
#include <optional>
#include <vector>

namespace companions {
using Text = std::vector<uint16_t>;
struct Page {
    Text name, line;
    bool rtl{};
};
struct Rule {
    char map[16];
    uint8_t era, actor, period, type, check, second, argument, alternate;
    uint16_t start, stop;
    uint32_t trigger, message, key, a, b, c, priority;
    std::string_view area() const {
        // Older imports labeled the later fairy map "ocean" and the
        // childhood fairy guide's outdoor dialogue "world".
        std::string_view location = map;
        if ((era == 2 && location == "ocean") || (!era && actor == 3 && location == "world"))
            return "fairy";
        return location;
    }
};
static_assert(sizeof(Rule) == 56);
struct Glyph {
    uint32_t code;
    uint16_t sjis, advance;
    uint8_t alpha[56 * 56];
};
static_assert(sizeof(Glyph) == 3144);
struct Library {
    bool japanese{}, spanish{}, korean{}, official{};
    unsigned spanishCell(const Glyph &g) const {
        unsigned code = g.sjis;
        if (spanish) {
            constexpr std::u32string_view letters = U"\u00e1\u00e9\u00ed\u00f3\u00fa\u00f1\u00fc\u00bf\u00a1\u00c1\u00c9\u00cd\u00da";
            constexpr std::string_view cells = "<$#`}{]>=_*';";
            auto at = letters.find(g.code);
            if (at != letters.npos) {
                return cells[at];
            }
            if (g.code == 0x201c || g.code == 0x201d) code = '"';
        }
        return code;
    }
    std::vector<uint8_t> faces;
    std::vector<Glyph> glyphs;
    std::vector<Rule> rules;
    std::map<uint32_t, Page> pages, overlay;
    std::map<uint32_t, std::string> events;
    const Page &chat(unsigned id) const {
        auto it = overlay.find(id);
        return it == overlay.end() ? pages.at(id) : it->second;
    }
    std::set<uint32_t> topicStarts, debora;
    std::array<Text, 16> speakers;
    std::map<unsigned, uint16_t> unicode, codes;
    std::map<std::pair<std::string, uint32_t>, uint32_t> links;
    unsigned cue(std::string_view room, unsigned message) const {
        if (!links.empty()) {
            auto it = links.find({std::string(room), message});
            if (it != links.end())
                return it->second;
        }
        return response(room, message);
    }
    std::array<uint8_t, 88> initial{};
    std::array<uint8_t, 3600> levels{};

    struct Gear {
        char name[24];
        uint16_t buy, sell, power;
    };
    static_assert(sizeof(Gear) == 30);
    bool wardrobe{};
    std::array<uint8_t, 260> allowed{};
    std::array<Gear, 4> extra{};

    bool load(std::istream &f) {
        struct Header {
            char magic[8];
            uint32_t jp, count, pages, links, letters, width;
        } h{};
        auto rd = [&](auto *p, size_t n = 1) {
            return bool(f.read(reinterpret_cast<char *>(p), sizeof(*p) * n));
        };
        if (!rd(&h))
            return false;
        const std::string_view version(h.magic, 8);
        wardrobe = version == "B5TALK02";
        if ((!wardrobe && version != "B5TALK01") || h.jp > 3 || h.count != 14444 || h.pages > 16000 ||
            h.links > 50000 || h.letters > 9000 || h.width != 48)
            return false;
        japanese = h.jp == 1;
        spanish = h.jp == 2;
        korean = h.jp == 3;
        glyphs.resize(h.letters + 16);
        faces.resize(96 * 48 * 48 * 4);
        rules.resize(h.count);
        if (!rd(faces.data(), faces.size()) || !rd(&initial) || !rd(&levels) ||
            !rd(glyphs.data() + 16, h.letters) || !rd(rules.data(), h.count))
            return false;
        for (unsigned i = 16; i < glyphs.size(); ++i) {
            auto &g = glyphs[i];
            if (g.advance < 1 || g.advance > 64)
                return false;
            unicode[g.code] = i;
            if (g.sjis)
                codes[g.sjis] = i;
        }
        for (unsigned i = 32; i < 127; ++i)
            if (!unicode.contains(i))
                return false;
        for (unsigned i = 0; i < h.links; ++i) {
            char area[16];
            uint32_t a, b;
            if (!rd(&area) || area[15] || !rd(&a) || !rd(&b))
                return false;
            links[{area, a}] = b;
        }
        size_t remaining = 4000000;
        for (unsigned i = 0; i < h.pages; ++i) {
            uint32_t id;
            if (!rd(&id) || pages.contains(id))
                return false;
            auto &p = pages[id];
            for (auto *s : {&p.name, &p.line}) {
                uint16_t len;
                if (!rd(&len) || len > 2048 || len > remaining)
                    return false;
                remaining -= len;
                s->resize(len);
                if (len && !rd(s->data(), len))
                    return false;
                for (auto c : *s)
                    if (c >= glyphs.size() || !c || (c >= 8 && c < 16 && !(korean && korean::particle(c))))
                        return false;
                if (korean && !korean::balanced(*s))
                    return false;
            }
        }
        for (auto &r : rules) {
            if (r.map[15] || r.era > 4 || !pages.contains(r.message))
                return false;
            topicStarts.insert(r.message);
            if (r.actor == 7)
                debora.insert(r.message);
            // Some family lines refer to an absent spouse. Use the name in
            // the dialogue language even if the adventure log uses another.
            if (r.actor < speakers.size() && speakers[r.actor].empty()) {
                const auto &tag = pages.at(r.message).name;
                if (!tag.empty() && tag.size() <= 16 &&
                    std::all_of(tag.begin(), tag.end(), [](auto c) { return c >= 16; }))
                    speakers[r.actor] = tag;
            }
        }
        for (auto k : {11430, 11436, 11442, 11443, 11444, 11446, 11447, 11458})
            if (!pages.contains(k))
                return false;
        if (wardrobe) {
            if (!rd(&allowed) || !rd(&extra) ||
                std::any_of(allowed.begin(), allowed.end(), [](auto v) { return v > 1; }))
                return false;
            for (auto &piece : extra) {
                if (!piece.name[0] || piece.name[23] || !piece.power || piece.power > 255 || !piece.buy ||
                    piece.sell > piece.buy)
                    return false;
                // Labels can reach the native message formatter.
                for (unsigned i = 0; i < 24 && piece.name[i]; ++i) {
                    uint8_t c = piece.name[i];
                    if (c >= 0x81 && c <= 0x9f) {
                        uint8_t next = piece.name[++i];
                        if (next < 0x40 || next == 0x7f || next > 0xfc)
                            return false;
                    } else if (c < 32 || c > 126 || c == '@' || c == '%' || c == '[' || c == ']')
                        return false;
                }
            }
        }
        return f.peek() == EOF;
    }
    Text literal(std::u32string_view str) const {
        Text t;
        for (unsigned c : str) {
            auto it = unicode.find(c);
            t.push_back(it == unicode.end() ? unicode.at('?') : it->second);
        }
        return t;
    }
    Text name(std::string_view bytes) const {
        Text t;
        for (size_t i = 0; i < bytes.size() && bytes[i]; ++i) {
            unsigned c = uint8_t(bytes[i]);
            if (c >= 128 && i + 1 < bytes.size())
                c = c * 256 + uint8_t(bytes[++i]);
            auto it = codes.find(c);
            if (it == codes.end())
                return {};
            t.push_back(it->second);
        }
        return t;
    }
};
inline bool fieldRigs{};
inline std::filesystem::path companionFolder() {
    using namespace ps2::os;
    if (auto config = env("DQ5_LANGUAGE_FILE"); !config.empty())
        return path(config).parent_path() / "companions";
    if (auto folder = env("BIANCA_COMPANIONS"); !folder.empty())
        return path(folder);
    return path(env("BIANCA_DS")).parent_path();
}
inline const Library *library() {
    static const auto data = []() -> std::unique_ptr<Library> {
        if (ps2::os::env("BIANCA_DS_DISABLED") == "1")
            return {};
        auto file = ps2::os::env("BIANCA_DS");
        auto path = ps2::os::path(file);
        if (file.empty()) {
            auto folder = companionFolder();
            if (folder.empty())
                return {};
            bool ja = ps2::os::env("DQ5_LANGUAGE") == "ja";
            path = folder / (ja ? "ja.bchat" : "en.bchat");
            std::error_code ec;
            if (ps2::os::env("DQ5_LANGUAGE") == "es" && std::filesystem::is_regular_file(folder / "es.bchat", ec))
                path = folder / "es.bchat";
            if (ps2::os::env("DQ5_LANGUAGE") == "ko" && std::filesystem::is_regular_file(folder / "ko.bchat", ec))
                path = folder / "ko.bchat";
            if (!std::filesystem::is_regular_file(path, ec))
                path = folder / (ja ? "en.bchat" : "ja.bchat");
            if (!std::filesystem::is_regular_file(path, ec))
                return {};
        }
        auto lib = std::make_unique<Library>();
        std::ifstream f(path, std::ios::binary);
        if (!lib->load(f)) {
            std::fprintf(stderr, "[party] Invalid companion library, keeping original game\n");
            return {};
        }
        const auto lang = ps2::os::env("DQ5_LANGUAGE");
        // Its story messages need the character table of the Korean disc.
        if (lib->korean && lang != "ko") {
            std::fprintf(stderr, "[party] The Korean script needs the Korean edition, keeping original game\n");
            return {};
        }
        lib->official = ps2::os::env("BIANCA_TRANSLATION") == "ds-en";
        if (!lib->official && !lib->pages.contains(266))
            std::fprintf(stderr, "[party] Reimport your DS game to add the sisters' cabin conversation.\n");
        if (lang == "zh" || lang == "ar" || lang == "ko") {
            Translation<Library> text{*lib, lang == "zh" ? 1u : lang == "ar" ? 2u : 3u};
            text.load(ps2::os::path(ps2::os::env("BIANCA_COMPANION_FONT")),
                      // Text packs translate the other cartridges.
                      ps2::os::path(lib->korean ? "" : ps2::os::env("BIANCA_COMPANION_TEXT")));
        }
        std::fprintf(stderr, "[party] %s, %zu rules, built-in responses, %zu custom links\n",
                     lib->japanese ? "Japanese" : lib->spanish ? "Spanish" : lib->korean ? "Korean" : "English",
                     lib->rules.size(), lib->links.size());
        return lib;
    }();
    return data.get();
}

struct Speech {
    Page page;
    int icon{};
    struct Reply {
        Page page;
        int icon{};
    };
    std::vector<Reply> replies{};
    size_t cursor{};
    bool more() const { return cursor < replies.size(); }
    bool advance() {
        if (!more())
            return false;
        auto &reply = replies[cursor++];
        page = std::move(reply.page);
        icon = reply.icon;
        return true;
    }
};
struct Choice {
    unsigned actor{}, message{};
    Text name;
    bool reserve{}, accessible{}, alive{};
    Speech speech;
};
struct PartyList {
    std::vector<Choice> rows;
    uint64_t token{};
};
inline PartyList list;
inline std::atomic<uint64_t> selected{};
inline std::atomic<bool> request{}, choosing{}, ready{}, chatEnabled{};
inline std::mutex lock;
inline Speech next;
inline void publish(Speech speech) {
    std::lock_guard guard(lock);
    if (!ready) {
        list = {};
        next = std::move(speech);
        ready = true;
    }
}
} // namespace companions
