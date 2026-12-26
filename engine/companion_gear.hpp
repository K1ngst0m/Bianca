#pragma once
#include "item_table.hpp"
#include "guest_actor.hpp"
#include "companion_growth.hpp"

namespace bianca::detail {
// Allocate private rows for the four articles absent from the base game.
// In particular the two native stones at the end of the table are still
// used by event scripts. They are not safe spare IDs.
struct Wardrobe : ItemTable {
    static constexpr unsigned person = 5, record = GuestActor::record;
    static constexpr unsigned lessons = stamp + 32, mirror = lessons + 64;
    static constexpr unsigned spell(unsigned id) {
        switch (id) {
        case 31:
            return 48;
        case 25:
            return 35;
        case 39:
            return 34;
        case 46:
            return 42;
        case 5:
            return 16;
        case 133:
            return 52;
        case 19:
            return 30;
        case 37:
            return 46;
        case 33:
            return 41;
        case 21:
            return 31;
        case 6:
            return 17;
        default:
            return 0;
        }
    }
    static bool learn(Bytes levels, std::array<uint16_t, 32> &out) {
        if (levels.size() != 3600 || companionHash(levels) != 0x8f829116)
            return false;
        Memory m{levels};
        unsigned n = 0;
        for (unsigned i = 1; i < 100; ++i) {
            for (unsigned b : {16, 24}) {
                auto id = m.half(i * 36 + b);
                if (!id)
                    continue;
                if (!spell(id) || n + 2 > out.size())
                    return false;
                out[n++] = uint16_t(i);
                out[n++] = uint16_t(spell(id));
            }
        }
        return n != 0;
    }
    static bool validTemplate(Memory m, unsigned ptr) {
        return ptr >= 0x480000 && ptr <= m.bytes.size() - (32 + stride * 6) && m.word(ptr) == 0x41525043 &&
               m.word(ptr + 4) == 32 && m.word(0x7047b8) == ptr + 32 &&
               m.half(ptr + 32 + stride * person) == person &&
               m.half(ptr + 32 + stride * person + 38) == person;
    }
    static void restore(uint8_t *ram) {
        Memory m{{ram, 0x2000000}};
        if (m.word(stamp) != marker)
            return;
        auto cp = m.word(0x7047b4);
        if (validTemplate(m, cp) && cp == m.word(stamp + 8)) {
            unsigned dest = cp + 32 + stride * person + 64;
            if (!std::memcmp(ram + dest, ram + mirror, 64))
                std::memcpy(ram + dest, ram + lessons, 64);
        }
        if (active(m))
            std::memcpy(ram + pointer, ram + stamp + 4, 4);
        std::memset(ram + stamp, 0, end - stamp);
    }
    static constexpr unsigned prototype[]{52, 52, 81, 120};
    static bool validItems(Memory m, unsigned base) {
        return base >= 0x480020 && base <= m.bytes.size() - count * stride &&
               base == m.word(pointer - 4) + 32 && m.word(base - 32) == 0x52504d49 &&
               m.word(pointer + 4) == base + count * stride;
    }
    // An ordinary card may outlive the optional cartridge. Keep high IDs
    // addressable without rewriting player inventory or inventing DS data.
    static void fallback(uint8_t *ram) {
        Memory m{{ram, 0x2000000}};
        if (!GuestActor::saved(m)) {
            if (active(m))
                restore(ram);
            return;
        }
        if (active(m))
            return;
        auto base = m.word(pointer);
        if (!validItems(m, base))
            return;
        if (m.word(stamp) == marker)
            restore(ram);
        if (std::any_of(ram + stamp, ram + end, [](uint8_t c) { return c != 0; }))
            return;
        std::memcpy(ram + data, ram + base, count * stride);
        for (unsigned i = 0; i < 4; ++i) {
            auto p = data + (count + i) * stride;
            std::memcpy(ram + p, ram + base + prototype[i] * stride, stride);
            ram[p + 64] |= 1u << person;
        }
        std::memcpy(ram + stamp, &marker, 4);
        std::memcpy(ram + stamp + 4, &base, 4);
        std::memcpy(ram + pointer, &data, 4);
    }
    template <class Library> static bool apply(uint8_t *ram, const Library &lib) {
        Memory m{{ram, 0x2000000}};
        if (!lib.wardrobe) {
            fallback(ram);
            return false;
        }
        if (active(m)) {
            if (m.word(stamp + 8))
                return true;
            restore(ram);
        }
        if (!GuestActor::saved(m))
            return false;
        auto base = m.word(pointer), cp = m.word(0x7047b4);
        if (!validItems(m, base) || !validTemplate(m, cp))
            return false;
        std::array<uint16_t, 32> spells{};
        if (!learn(lib.levels, spells))
            return false;
        if (m.word(stamp) == marker)
            restore(ram);
        if (std::any_of(ram + stamp, ram + end, [](uint8_t v) { return v != 0; }))
            return false;
        auto put = [&](unsigned addr, unsigned v) { std::memcpy(ram + addr, &v, 4); };
        auto skills = cp + 32 + stride * person + 64;
        std::memcpy(ram + lessons, ram + skills, 64);
        std::memcpy(ram + mirror, spells.data(), 64);
        std::memcpy(ram + data, ram + base, count * stride);
        constexpr unsigned mask = 1u << person;
        for (unsigned i = 1; i < count; ++i) {
            auto p = data + i * stride;
            if (m.half(p + 68) >= 1 && m.half(p + 68) <= 5)
                put(p + 64, (m.word(p + 64) & ~mask) | (lib.allowed[i] ? mask : 0u));
        }
        // Use the native double-strike, plain dress and shield behaviours.
        // The menu label, prices and attack/defense come from the cartridge.
        for (unsigned i = 0; i < 4; ++i) {
            auto p = data + (count + i) * stride;
            const auto &piece = lib.extra[i];
            std::memcpy(ram + p, ram + base + prototype[i] * stride, stride);
            for (unsigned off : {0u, 24u})
                std::memcpy(ram + p + off, piece.name, 24);
            put(p + 56, piece.buy);
            put(p + 60, piece.sell);
            put(p + 64, mask);
            put(p + 72, piece.power);
        }
        put(stamp, marker);
        put(stamp + 4, base);
        put(stamp + 8, cp);
        std::memcpy(ram + skills, ram + mirror, 64);
        put(pointer, data);
        std::fprintf(stderr, "[party] Installed local equipment and spell progression\n");
        return true;
    }
    // Only at recruitment. Keep the actual ring, veil and gifts already
    // handed over by the event. No rewrite of an existing player's loadout.
    static void equip(uint8_t *ram) {
        Memory m{{ram, 0x2000000}};
        if (!active(m))
            return;
        unsigned bag = record + 264, gear = record + 288;
        if (m.half(bag) != 58 || m.half(bag + 2) != 87 || m.half(bag + 4) != 120 || m.half(bag + 6) != 140)
            return;
        for (unsigned p : {bag, gear}) {
            std::memmove(ram + p + 4, ram + p + 6, 18);
            std::memset(ram + p + 22, 0, 2);
        }
        const uint16_t outfit[]{260, 262};
        std::memcpy(ram + bag, outfit, sizeof(outfit));
    }
};
} // namespace bianca::detail
