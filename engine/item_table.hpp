#pragma once
#include "memory.hpp"

namespace bianca::detail {
// Player items are indexed by a 16-bit ID. The bag's 260 positions are
// independent of that ID. Keep the original item and skill blocks intact.
struct ItemTable {
    static constexpr unsigned count = 260, extended = count + 4, stride = 160;
    static constexpr unsigned stamp = 0xc0000, data = stamp + 0x1000, pointer = 0x7047d4;
    static constexpr unsigned marker = 0x31495442, end = data + extended * stride;
    static bool active(Memory m) {
        return m.word(pointer) == data && m.word(stamp) == marker &&
               m.word(stamp + 4) == m.word(pointer - 4) + 32;
    }
    // The base stock is a byte table. The shop copies that row to a
    // wide scratch list before opening. Extend only that list, preserving
    // the original item IDs, prices and the zero terminator.
    static constexpr unsigned sundries = 33, shelf = 0x79b2e0, shop = 0x743ff0;
    static constexpr unsigned lastRow = stamp + 12, spareQuantity = stamp + 14;
    static bool local(Memory m) { return active(m) && m.word(stamp + 8) != 0; }
    static void stock(uint8_t *ram, unsigned row) {
        if (row != sundries)
            return;
        Memory m{{ram, 0x2000000}};
        constexpr unsigned native = 0x6b53f0 + sundries * 11;
        if (!local(m) || m.bytes[native] != 10 || m.bytes[native + 1] != 6 || m.bytes[native + 2] != 2 ||
            m.word(shelf + 12) != 0)
            return;
        for (unsigned i = 0; i < 6; ++i)
            if (!m.half(shelf + 2 * i) || m.half(shelf + 2 * i) != m.bytes[native + 3 + i])
                return;
        uint16_t item = count + 3;
        std::memcpy(ram + shelf + 12, &item, 2);
        ram[lastRow] = 0xff;
        ram[spareQuantity] = 1;
    }
    // The shop has six rows and exactly six quantity counters. Keep the
    // native buy, cancel and wrap logic by moving a six-item view over
    // the seven offers. Include the off-screen quantity in quick saves.
    static unsigned scroll(uint8_t *ram, unsigned context, unsigned cursor) {
        if (context != shop || cursor >= 6)
            return cursor;
        Memory m{{ram, 0x2000000}};
        if (m.half(shop + 4756) != 2 || !local(m) || m.word(shelf + 12) != count + 3)
            return cursor;
        const unsigned list = m.word(shop + 4752), window = m.word(shop + 4680);
        if ((list != shelf && list != shelf + 2) || window < 0x72e6b0 || window >= 0x72e6b0 + 16 * 0xb44 ||
            (window - 0x72e6b0) % 0xb44 || m.half(window + 2160) != 6 || m.half(window + 2164) != cursor)
            return cursor;
        const auto previous = ram[lastRow];
        const bool lower = list != shelf;
        bool next = lower;
        unsigned row = cursor;
        if (!lower && cursor == 5 && (previous == 4 || previous == 0)) {
            next = true;
            row = previous == 0 ? 5 : 4;
        } else if (lower && cursor == 0 && (previous == 1 || previous == 5)) {
            next = false;
            row = previous == 5 ? 0 : 1;
        }
        if (lower != next) {
            auto qty = ram + shop + 4758;
            uint16_t incoming = ram[spareQuantity];
            ram[spareQuantity] = qty[next ? 0 : 10];
            std::memmove(qty + (next ? 0 : 2), qty + (next ? 2 : 0), 10);
            std::memcpy(qty + (next ? 10 : 0), &incoming, 2);
            unsigned start = shelf + 2 * next;
            std::memcpy(ram + shop + 4752, &start, 4);
            ram[window + 2164] = static_cast<uint8_t>(row);
        }
        ram[lastRow] = static_cast<uint8_t>(row);
        return row;
    }
    static std::string_view label(Memory m, unsigned index) {
        const auto base = m.word(pointer);
        if ((base != 0x7526e0 && !active(m)) || index >= limit(m)) return {};
        return m.string(base + index * stride, 24, true);
    }
    static unsigned limit(Memory m) { return active(m) ? extended : count; }
};
} // namespace bianca::detail
