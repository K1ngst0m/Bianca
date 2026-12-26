#pragma once
#include "story.hpp"
#include <algorithm>
#include <string>
#include <vector>

namespace bianca {
// A scenario is a setup recipe, not a live script predicate. Build this
// optional reverse index once, outside the tick, from verified local data.
struct ScenarioFlag {
    std::array<char, 2> code;
    uint16_t bit;
    Flag key() const { return {bit, {code.data(), 2}}; }
    bool operator==(const ScenarioFlag &) const = default;
};
struct Scenario {
    unsigned id, chapter;
    std::string title, label; // Embedded title and optional edition-specific directory label.
    std::vector<ScenarioFlag> sets;
    bool mentions(Flag f) const {
        return std::any_of(sets.begin(), sets.end(), [&](const auto &item) {
            return item.bit == f.bit && item.key().bank() == f.bank();
        });
    }
};
class Scenarios {
    std::vector<Scenario> catalog;
    using Block = std::span<const uint8_t>;
    static unsigned word(Block b, size_t p) {
        return unsigned(b[p]) | unsigned(b[p + 1]) << 8 | unsigned(b[p + 2]) << 16 | unsigned(b[p + 3]) << 24;
    }
    static unsigned half(Block b, size_t p) { return unsigned(b[p]) | unsigned(b[p + 1]) << 8; }
    static bool decode(Block b, Scenario &s) {
        if (b.size() < 160 || b.size() % 16)
            return false;
        const std::string_view bytes{reinterpret_cast<const char *>(b.data()), b.size()};
        if (!bytes.starts_with("TITL") || bytes.substr(32, 4) != "AGE " || bytes.substr(128, 4) != "CHAR")
            return false;
        s.title = bytes.substr(4, 28);
        if (auto p = s.title.find('\0'); p != s.title.npos)
            s.title.resize(p);
        s.chapter = half(b, 36);
        if (s.title.empty() || s.chapter > 5)
            return false;
        for (size_t off = 144; off < b.size(); off += 16) {
            const auto tag = bytes.substr(off, 4);
            if (tag == "NULL")
                return true;
            if (tag != "FLAG")
                continue;
            const auto count = half(b, off + 6);
            const auto code = bytes.substr(off + 4, 2);
            if (count > (b.size() - off - 8) / 2 || !std::all_of(code.begin(), code.end(), [](char c) {
                    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
                }))
                return false;
            for (unsigned j = 0; j < count; ++j) {
                unsigned bit = half(b, off + 8 + 2 * j);
                if (bit >= (code == "gl" ? 10240u : 128u))
                    return false;
                s.sets.push_back({{code[0], code[1]}, uint16_t(bit)});
            }
            off += ((8 + 2 * count - 1) / 16) * 16;
        }
        return false;
    }

  public:
    // Supply DATA/EVENTFLAG/evflg0.dat through evflg3.dat in numeric order.
    bool load(const std::array<Block, 4> &volumes, Block labels = {}) {
        catalog.clear();
        if (!labels.empty() && labels.size() != 511 * 48)
            return false;
        std::vector<Scenario> result;
        for (unsigned part = 0; part < 4; ++part) {
            const auto b = volumes[part];
            const unsigned count = part == 3 ? 39 : 100;
            size_t end = 16 + count * 8;
            if (b.size() < end || b.size() > 1024 * 1024 || word(b, 0) != count)
                return false;
            for (unsigned i = 0; i < count; ++i) {
                const auto off = word(b, 16 + 8 * i), n = word(b, 20 + 8 * i);
                if (off < end || off % 16 || off > b.size() || n > b.size() - off)
                    return false;
                Scenario s{100 * part + i, 0, {}, {}, {}};
                if (!decode(b.subspan(off, n), s))
                    return false;
                if (!labels.empty()) {
                    const unsigned row = 48 * s.id;
                    if (half(labels, row + 2) != part || half(labels, row + 4) != i)
                        return false;
                    const auto chapter = half(labels, row);
                    // The final four setup recipes are absent from the directory.
                    if (chapter != 0xffff) {
                        if (chapter != s.chapter)
                            return false;
                        const auto name =
                            std::string_view(reinterpret_cast<const char *>(labels.data() + row + 6), 42);
                        const auto len = name.find('\0');
                        if (!len)
                            return false;
                        s.label = name.substr(0, len);
                    }
                }
                result.push_back(std::move(s));
                end = off + n;
            }
        }
        catalog = std::move(result);
        return true;
    }
    std::span<const Scenario> entries() const { return catalog; }
};
} // namespace bianca
