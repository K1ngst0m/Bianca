#pragma once
#include "memory.hpp"
#include <utility>
#include <vector>

namespace bianca::detail {
// Two unused bits in the same saved global bank as the family visit and
// tower treasure. Copying the adventure copies both decisions. No slot
// numbers, equipment, localized spellings or external files identify her.
struct Adventure {
    enum Mode : uint8_t { unmarked, remaster, classic, debora };
    static constexpr unsigned first = 6709, address = 0x84ca80 + first / 8, shift = first % 8;
    static constexpr unsigned mask = 3u << shift;
    static_assert(shift < 7);
    static Mode read(const uint8_t *ram) { return Mode((ram[address] & mask) >> shift); }
    static void set(uint8_t *ram, Mode mode) {
        ram[address] = uint8_t((ram[address] & ~mask) | (unsigned(mode) << shift));
    }
};

// The resident allocator must run on the field thread with a normal guest
// stack. Pass it a one-shot request, never a pointer into a session view.
struct GuestActor {
    static constexpr unsigned registry = 0x822d00, program = 0x84d950 + 768;
    static inline void (*beginRoom)(uint8_t *, unsigned){};
    // A single enlarged room in unused low memory. The original archive is
    // still owned and unloaded by the native scene loader.
    static constexpr unsigned roomStamp = 0xd4000, tower = roomStamp + 32, size = 0x8f0,
                              shelfShape = tower + 0x7d0, magic = 0x31524342;
    static constexpr unsigned cabinSize = 0xb70;
    static bool cabin(Memory m) {
        return m.word(program) == tower && m.word(roomStamp) == magic && m.word(tower - 16) == 0x54534341 &&
               m.word(tower - 4) == cabinSize && m.word(tower + 16) == 11 && m.word(tower + 20) == tower + 0x3f0;
    }
    static bool expanded(Memory m) {
        return m.word(program) == tower && m.word(roomStamp) == magic && m.word(tower - 16) == 0x54534341 &&
               m.word(tower - 4) == size && m.word(tower + 16) == 6 && m.word(tower + 20) == tower + 0x2d0;
    }
    // The villa has one party instance sharing a native model with a resident.
    static constexpr unsigned siblingPage = 0xb8000;
    static constexpr unsigned record = 0x788030 + 5 * 348;
    static constexpr std::string_view name = "\x83\x66\x83\x7b\x83\x89";
    static constexpr std::string_view latin = "Debora";
    // In the character table of the Korean disc.
    static constexpr std::string_view hangul = "\x81\x64\x81\xce\x81\x53";
    static_assert(name.size() == latin.size() && name.size() == hangul.size() && name.size() < 10);
    static bool legacy(Memory m, unsigned offset) {
        if (m.half(offset) != 5 || m.half(offset + 2) != 5)
            return false;
        auto label = m.string(offset + 4, 10, true);
        return label == name || label == latin;
    }
    static bool saved(Memory m) {
        if (m.half(record + 54) != 5 || m.half(record + 56) != 5)
            return false;
        auto mode = Adventure::read(m.bytes.data());
        if (mode != Adventure::unmarked)
            return mode == Adventure::debora;
        // Logs made before the story selector carried a fixed name only.
        return legacy(m, record + 54);
    }
    static bool needsExpansion(const uint8_t *ram) {
        const auto mode = Adventure::read(ram);
        return mode == Adventure::remaster || mode == Adventure::debora ||
               (mode == Adventure::unmarked && saved({{ram, Adventure::address + 1}}));
    }
    // This companion has a fixed name. Keep every spelling readable on
    // imported adventure logs without touching any player-named member.
    static void localize(uint8_t *ram, std::string_view language) {
        auto *label = ram + record + 58;
        const bool english = language == "en" || language == "es" || language == "it";
        const auto target = english ? latin : language == "ko" ? hangul : name;
        for (auto source : {name, latin, hangul})
            if (!std::memcmp(label, source.data(), source.size()) && !label[source.size()])
                std::memcpy(label, target.data(), target.size());
    }
    unsigned image{}, count{}, actors{}, model{}, key{}, node{};
    std::array<float, 4> pose{};
    using Changes = std::vector<std::pair<unsigned, std::vector<uint8_t>>>;
    Changes changes;
    void reset() { *this = {}; }
    bool take(const Memory &m, unsigned *args) {
        auto requested = std::exchange(image, 0u);
        if (!requested || requested != m.word(program) || count != m.word(registry + 17256) ||
            actors != m.word(0x7fb7b8))
            return false;
        args[0] = registry;
        args[1] = args[3] = model;
        args[2] = key;
        std::memcpy(args + 4, pose.data(), sizeof(pose));
        return true;
    }
    // A snapshot between requesting a resident and running its constructor
    // must still be a playable, unmodified scene. Install the script only
    // after the allocator reports an actual, independently bound actor.
    void bound(uint8_t *ram) {
        Memory m{{ram, 0x2000000}};
        if (m.word(registry + 17256) != count + 1 || m.word(0x7fb7b8) != actors + 1)
            return;
        auto row = registry + count * 192;
        if (m.word(row + 144) != key || m.word(row + 148) != model || m.word(row + 184) != actors)
            return;
        node = m.word(0x7b7880 + actors * 992);
        if (node < 0x9363a0 || node >= 0x9363a0 + 32 * 656 || (node - 0x9363a0) % 656) {
            reset();
            return;
        }
        for (const auto &[at, data] : changes)
            std::memcpy(ram + at, data.data(), data.size());
        changes.clear();
    }
};
inline GuestActor guest;
} // namespace bianca::detail
