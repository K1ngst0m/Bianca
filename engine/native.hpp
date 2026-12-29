#pragma once
#include "memory.hpp"
#include <string>

namespace bianca::detail {
// Borrowed simulation-thread observations. Never keep the memory view after resuming.
struct Game {
    Memory m;
    // The native bestiary records each encounter separately from its
    // minimum level, defeat and item counters. An escape can still count.
    bool encountered(unsigned id) const {
        return id < 244 && m.half(0x799e28 + id * 16) == 1;
    }
    Scene scene() const {
        switch (m.word(0x82d5f0)) {
        case 0x72b880:
            return Scene::field;
        case 0x72cf80:
            return Scene::world;
        case 0x747780:
            return Scene::battle;
        default:
            return Scene::unknown;
        }
    }

    // The first window in each three-window battle group is a status
    // panel. Only join neighbors at rest. The other windows belong to
    // effects and commands, even when they have the same width.
    unsigned restingCards() const {
        if (scene() != Scene::battle) return 0;
        unsigned mask = 0;
        for (unsigned i = 0; i < 4; ++i) {
            const unsigned w = 0x72e6b0 + i * 3 * 0xb44;
            if (m.half(w + 0x86a) && !m.bytes[w + 0x87f] && m.half(w + 0x862) == 96 &&
                m.half(w + 0x864) == 96 && m.half(w + 0x86c) == 40 + 112 * i && m.half(w + 0x86e) == 284)
                mask |= 1u << i;
        }
        return mask;
    }

    struct Reveal {
        unsigned state, length;
        float pen;
        bool started;
    };
    Reveal reveal() const {
        return {m.half(0x7454b2), m.half(0x745a74), m.read<float>(0x745a78), m.bytes[0x745a7c] != 0};
    }
    template <class Store> bool advance(float pen, Store store) const {
        const auto r = reveal();
        if (r.state != 1 || r.length > 512 || !(r.pen >= 0 && r.pen < pen && pen <= r.length))
            return false;
        store(0x745a78, std::bit_cast<uint32_t>(pen));
        return true;
    }
    std::string_view message() const { return m.string(0x745a7c, 512, true); }
    std::string_view map() const { return m.string(0x7b7840, 16, true); }
    std::string_view loading() const { return m.string(0x8271cc, 16, true); }
    auto mapPrefix() const { return m.bytes.subspan(0x7b7840, 19); }
    auto loadingPrefix() const { return m.bytes.subspan(0x8271cc, 19); }
    unsigned fieldMask() const { return m.word(0x7b7804); }
    bool canWalk() const { return !m.half(0x7451f8) && (fieldMask() & 3) == 3; }
    bool title() const {
        return !m.word(0x82d5f0) && m.word(0x82d5f4) == 0x71f1c0 && m.word(0x82d5f8) == 0x71f580;
    }
    Scene active() const { return camera("1") ? scene() : Scene::unknown; }
    // Inactive scenes retain camera pointers. Verify the active owner and projection first.
    unsigned camera(const char *mode) const {
        if (!mode)
            return 0;
        auto owner = m.word(0x82d5f0);
        unsigned expected;
        switch (owner) {
        case 0x72b880:
            expected = 0x81b480;
            break; // field
        case 0x72cf80:
            expected = 0x81a770;
            break; // overworld
        case 0x747780:
            expected = 0x81a9a0;
            break; // battle
        default:
            return 0;
        }
        if (owner != 0x72b880 && mode[0] != '1')
            return 0;
        const auto link = m.word(owner + 0x520);
        if (!link || link > 0x01fffffc || (link & 3) || m.word(link) != owner)
            return 0;
        const auto camera = m.word(owner + 0x320);
        if (camera != expected || m.word(owner + 0x510) != 0x3a001002)
            return 0;
        const bool battle = owner == 0x747780;
        if (m.word(camera + 0x160) != (battle ? 0x3f89fbe7u : 0x3f800000u) ||
            m.word(camera + 0x164) != (battle ? 0x3f8e5604u : 0x3f800000u))
            return 0;
        return camera;
    }
    // Resolve labels from this edition's own map directory. Some patch
    // editions translate only the enclosing region. Never print asset IDs.
    std::string place(const std::string &key, bool chinese) const {
        if (key.empty() || key == "BATTLE" || key == "WORLD")
            return {};
        auto text = [this](unsigned p) {
            std::string s;
            if (p < 0x480000 || p >= 0x1ffffc0)
                return s;
            for (unsigned i = 0; i < 63; i++) {
                unsigned c = m.bytes[p + i];
                if (!c)
                    return s;
                if (c < 32)
                    return std::string{};
                s += char(c);
            }
            return std::string{};
        };
        std::string region;
        for (unsigned i = 0x6d28f0; i < 0x6d3a90; i += 8) {
            auto id = text(m.word(i));
            if (id.empty())
                continue;
            bool exact = id == key;
            if (!exact && id != key.substr(0, 2) && id != key.substr(0, 2) + "out")
                continue;
            auto name = text(m.word(i + 4));
            if (name.empty())
                continue;
            if (chinese) {
                bool localized = true;
                for (size_t j = 0; j < name.size(); j++)
                    if ((unsigned char)name[j] >= 128) {
                        unsigned c = (unsigned char)name[j++];
                        // A translated name may end with a full-width floor
                        // number or letter. Kana still means untranslated.
                        unsigned trail = j < name.size() ? (unsigned char)name[j] : 0;
                        bool suffix = c == 0x82 && ((trail >= 0x4f && trail <= 0x58) ||
                                                   (trail >= 0x60 && trail <= 0x79) ||
                                                   (trail >= 0x81 && trail <= 0x9a));
                        if (!trail || (c < 0x88 && c != 0x81 && !suffix))
                            localized = false;
                    }
                if (!localized)
                    continue;
            }
            if (exact)
                return name;
            region = name;
        }
        return region;
    }
};
} // namespace bianca::detail
