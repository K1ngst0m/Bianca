#pragma once
#include "memory.hpp"
#include <array>
#include <map>

namespace bianca::detail {
// The HLE kernel never loads a BIOS into the top of the first MiB. The
// executable and overlays start at 1 MiB. Reserve one page bank below that
// boundary, only in an opted-in game and only if it is unused. Its bytes,
// including all offsets, travel with a checkpoint. A card needs no patch.
struct SceneBank {
    static constexpr unsigned extra = 100000;
    static constexpr unsigned start = 0xe0000, capacity = 0x10000, header = start + 16;
    static constexpr unsigned pointer = 0x9a14e4;
    static constexpr unsigned signature = 0x31475342, msda = 0x4144534d;
    struct Row {
        unsigned flags{}, offset{};
        std::string text;
        std::array<uint32_t, 12> prompts{};
    };
    Memory m;
    unsigned original{};
    std::map<unsigned, Row> rows;

    static bool installed(Memory m, unsigned address) {
        return address == header && m.word(start) == signature && m.word(start + 8) <= capacity &&
               m.word(header) == msda && m.word(header + 12) == header + 16;
    }
    // The visible command key still belongs to the original program.
    // A compact page index after the text preserves the actual topic
    // across checkpoints, even when one command contains several lines.
    static unsigned prompt(Memory m, unsigned key, unsigned page) {
        if (page >= 12 || !installed(m, m.word(pointer)))
            return 0;
        auto lo = m.word(start + 12), bytes = m.word(start + 8);
        if (lo < 32 || lo > bytes || (bytes - lo) % 12)
            return 0;
        for (unsigned i = start + lo; i < start + bytes; i += 12)
            if (m.word(i) == key && m.word(i + 4) == page)
                return m.word(i + 8);
        return 0;
    }
    bool read() {
        original = m.word(pointer);
        if (installed(m, original))
            original = m.word(start + 4);
        if (original < 0x480000 || original > m.bytes.size() - 16 || m.word(original) != msda ||
            m.word(original + 4) != 0x10000 || m.word(original + 12) != original + 16)
            return false;
        unsigned count = m.word(original + 8);
        if (!count || count > 2048 || count > (m.bytes.size() - original - 16) / 12)
            return false;
        for (unsigned n = 0; n < count; ++n) {
            unsigned r = original + 16 + 12 * n;
            unsigned id = m.word(r), data = m.word(r + 8);
            if (data < original + 16 + count * 12 || data >= m.bytes.size() || rows.contains(id))
                return false;
            rows.emplace(id, Row{m.word(r + 4), data, {}});
        }
        return true;
    }
    bool set(unsigned id, std::string text, unsigned topic = 0) {
        if (text.empty() || text.size() > 2048 || text.find('\0') != std::string::npos)
            return false;
        rows[id] = {0xcccc0101, 0, std::move(text)};
        rows[id].prompts[0] = topic;
        return true;
    }
    // Each command may contain several zero-separated message pages.
    // Keep the final double terminator in encode(), just like a single row.
    bool append(unsigned id, std::string next, unsigned topic = 0) {
        auto it = rows.find(id);
        if (it == rows.end() || it->second.offset || next.empty() || next.size() > 2048 ||
            next.find('\0') != next.npos || (it->second.flags & 255) >= 12)
            return false;
        it->second.text.push_back('\0');
        it->second.text += next;
        it->second.prompts[it->second.flags & 255] = topic;
        ++it->second.flags;
        return true;
    }
    // Some residents keep their original greeting and add a reply.
    // Copy the native pages before extending the row so the archive
    // remains intact, including any control codes on its last page.
    bool follow(unsigned id, std::string next, unsigned topic) {
        auto it = rows.find(id);
        if (it == rows.end() || next.empty() || next.size() > 2048 || next.find('\0') != next.npos)
            return false;
        auto &row = it->second;
        if (row.offset) {
            auto n = row.flags & 255u;
            if (!n || n >= row.prompts.size())
                return false;
            std::string text;
            auto at = row.offset;
            for (unsigned i = 0; i < n; ++i) {
                if (at > m.bytes.size() || m.bytes.size() - at < 2049)
                    return false;
                auto page = m.string(at, 2049, true);
                if (page.empty() || page.size() > 2048)
                    return false;
                if (i)
                    text.push_back('\0');
                text += page;
                at += unsigned(page.size()) + 1;
            }
            row.offset = 0;
            row.text = std::move(text);
        }
        return append(id, std::move(next), topic);
    }
    bool encode(std::vector<uint8_t> &out) const {
        if (!original || rows.empty() || rows.size() > 2304)
            return false;
        if (m.word(start) != signature &&
            std::any_of(m.bytes.begin() + start, m.bytes.begin() + start + capacity,
                        [](auto x) { return x != 0; }))
            return false;
        out.assign(32 + 12 * rows.size(), 0);
        auto put = [&](unsigned i, unsigned v) { std::memcpy(out.data() + i, &v, 4); };
        put(0, signature);
        put(4, original);
        put(16, msda);
        put(20, 0x10000);
        put(24, unsigned(rows.size()));
        put(28, header + 16);
        unsigned r = 32;
        for (auto &[id, row] : rows) {
            put(r, id);
            put(r + 4, row.flags);
            put(r + 8, row.offset ? row.offset : start + unsigned(out.size()));
            if (!row.offset) {
                if (out.size() + row.text.size() + 2 > capacity)
                    return false;
                out.insert(out.end(), row.text.begin(), row.text.end());
                out.insert(out.end(), 2, 0);
            }
            r += 12;
        }
        put(12, unsigned(out.size()));
        for (const auto &[id, row] : rows)
            for (unsigned i = 0; i < row.prompts.size(); ++i) {
                auto topic = row.prompts[i];
                if (!topic || topic >= 500000)
                    continue;
                auto p = unsigned(out.size());
                if (p + 12 > capacity)
                    return false;
                out.resize(p + 12);
                put(p, id);
                put(p + 4, i);
                put(p + 8, topic);
            }
        put(8, unsigned(out.size()));
        return true;
    }
    static void commit(uint8_t *ram, const std::vector<uint8_t> &out) {
        std::memcpy(ram + start, out.data(), out.size());
        std::memcpy(ram + pointer, &header, 4);
    }
};
} // namespace bianca::detail
