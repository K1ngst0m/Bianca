#pragma once

#include <algorithm>
#include <cstdio>
#include "growth.hpp"
#include "memory.hpp"

namespace bianca::detail {
inline uint32_t companionHash(std::span<const uint8_t> bytes) {
    uint32_t h = 2166136261u;
    for (auto c : bytes)
        h = (h ^ c) * 16777619u;
    return h;
}

// Preserve the host's own level-up rolls, seeds, caps and reward messages.
// Convert the cartridge's absolute XP and stats to the host's difference table.
struct Progression {
    using Row = std::array<uint8_t, bianca::Growth::bytes>;
    static Row differences(std::span<const uint8_t, 3600> levels) {
        Row row{};
        bianca::detail::Memory m{levels};
        constexpr unsigned attributes[] = {12, 14, 4, 6, 32, 8, 10};
        for (unsigned j = 0; j < 7; j++)
            row[j] = uint8_t(m.half(36 + attributes[j]));
        int32_t previous = 0;
        for (unsigned i = 0; i < 98; i++) {
            unsigned a = (i + 1) * 36, b = a + 36;
            int32_t step = int32_t(m.word(b)) - int32_t(m.word(a)), delta = step - previous;
            std::memcpy(row.data() + 8 + i * 12, &delta, 4);
            previous = step;
            for (unsigned j = 0; j < 7; j++)
                row[24 + i * 12 + j] = uint8_t(m.half(b + attributes[j]) - m.half(a + attributes[j]));
        }
        return row;
    }
    // The eight live slots follow roster record IDs, independently of
    // party order. They are recycled after a change of formation. Never edit
    // the compressed templates, neighbouring slots or a modified curve.
    Row original{}, custom{};
    bool applied{};
    void apply(std::span<uint8_t> ram, std::span<const uint8_t, 3600> levels, bool enabled) {
        if (ram.size() != 0x2000000 || (!enabled && !applied))
            return;
        bianca::detail::Memory m{ram};
        if (enabled && (m.half(0x788030 + 348 * 5 + 54) != 5 || m.half(0x788030 + 348 * 5 + 56) != 5))
            return;
        for (unsigned i = 0; i < 8; i++) {
            unsigned p = 0x81bf90 + i * (4 + sizeof(Row));
            if (m.word(p) != 5)
                continue;
            auto slot = ram.subspan(p + 4, sizeof(Row));
            if (!enabled) {
                if (std::equal(slot.begin(), slot.end(), custom.begin()))
                    std::copy(original.begin(), original.end(), slot.begin());
                continue;
            }
            if (applied && std::equal(slot.begin(), slot.end(), custom.begin()))
                continue;
            if (companionHash(slot) != 0x23a0f33f || companionHash(levels) != 0x8f829116)
                continue;
            custom = differences(levels);
            bianca::Growth check;
            if (!check.load(custom) || check.threshold(10) != 8578 || check.threshold(11) != 10058 ||
                check.threshold(99) != 7372196)
                return;
            std::copy(slot.begin(), slot.end(), original.begin());
            std::copy(custom.begin(), custom.end(), slot.begin());
            applied = true;
            std::fprintf(stderr, "[party] Debora progression installed in live slot %u\n", i);
        }
        if (!enabled)
            applied = false;
    }
};
} // namespace bianca::detail
