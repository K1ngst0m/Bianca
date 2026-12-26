#pragma once
#include <bit>
#include "session.hpp"

namespace bianca {
// Names denote game gates. They do not assert that a cutscene is on screen.
enum class Milestone : uint16_t {
#define BIANCA_MILESTONE(key, bit) key = bit,
#include "milestones.inc"
#undef BIANCA_MILESTONE
};
struct NamedMilestone {
    Milestone gate;
    std::string_view name;
};
inline constexpr NamedMilestone milestones[]{
#define BIANCA_MILESTONE(key, bit) {Milestone::key, #key},
#include "milestones.inc"
#undef BIANCA_MILESTONE
};
constexpr std::optional<Milestone> milestone(std::string_view name) {
    for (auto &m : milestones)
        if (name == m.name)
            return m.gate;
    return {};
}
constexpr std::string_view milestoneName(unsigned bit) {
    for (auto &m : milestones)
        if (bit == unsigned(m.gate))
            return m.name;
    return {};
}
enum class Era { childhood, adulthood, secondGeneration };
enum class Route { undecided, bianca, flora, debora };

struct Flag {
    uint16_t bit;
    std::string_view region = "gl";
    bool expected = true;
    static constexpr Flag gate(Milestone m, bool expected = true) { return {uint16_t(m), "gl", expected}; }
    std::string_view bank() const { return region == "sa" ? "sn" : region; }
};
// A value snapshot. The active map prefix need not be the selected region.
struct Story {
    Stamp stamp;
    std::array<uint8_t, 3512> banks{};
    std::array<std::array<char, 2>, 68> regions{};
    unsigned active{};
    // The household gates are shared. Keep the actual choice in the snapshot
    // so a saved engagement can be distinguished even before recruitment.
    bool elderDaughter{};
    std::string_view region(unsigned slot) const {
        if (!stamp.generation || slot >= regions.size())
            return {};
        return {regions[slot].data(), 2};
    }
    static constexpr std::array<unsigned, 8> offsets{0, 1280, 3328, 3344, 3376, 3408, 3440, 3504};
    struct Change {
        unsigned bank, bit, slot;
        bool set;
        constexpr bool global() const { return bank == 0; }
    };
    // Compare snapshots from one session. Slots identify the shared
    // local bank even when another region happens to be selected.
    template <class Visit> bool changes(const Story &previous, Visit &&visit) const {
        if (!stamp.generation || stamp.generation != previous.stamp.generation || !stamp.tick ||
            stamp.tick - 1 != previous.stamp.tick || regions != previous.regions)
            return false;
        unsigned bank = 0;
        for (unsigned byte = 0; byte < banks.size(); ++byte) {
            auto mask = unsigned(banks[byte] ^ previous.banks[byte]);
            if (!mask)
                continue;
            while (bank + 1 < offsets.size() && byte >= offsets[bank + 1])
                ++bank;
            auto local = byte - offsets[bank];
            auto slot = bank == 1 ? local / 16 : 0u;
            if (bank == 1)
                local %= 16;
            while (mask) {
                auto k = unsigned(std::countr_zero(mask));
                visit(Change{bank, 8 * local + k, slot, bool(banks[byte] & (1 << k))});
                mask &= mask - 1;
            }
        }
        return true;
    }
    std::optional<bool> bit(unsigned bank, unsigned id, unsigned slot) const {
        constexpr unsigned limits[] = {10240, 128, 128, 256, 256, 256, 512, 64};
        if (!stamp.generation || bank >= 8 || id >= limits[bank] || (bank == 1 && slot >= 128))
            return {};
        const auto byte = offsets[bank] + (bank == 1 ? slot * 16 : 0) + id / 8;
        return bool(banks[byte] & (1u << (id % 8)));
    }
    std::optional<bool> test(Flag f) const {
        unsigned slot = 0;
        if (f.region != "gl") {
            // The ship and port share the same local bank.
            const auto key = f.bank();
            while (slot < regions.size() && region(slot) != key)
                ++slot;
            if (slot == regions.size())
                return {};
        }
        auto value = bit(f.region != "gl", f.bit, slot);
        if (!value)
            return {};
        return *value == f.expected;
    }
    std::optional<bool> test(Milestone m) const { return test(Flag{uint16_t(m)}); }
    std::optional<bool> all(std::span<const Flag> conditions) const {
        if (!stamp.generation)
            return {};
        bool result = true;
        for (const auto &condition : conditions) {
            auto value = test(condition);
            if (!value)
                return {};
            result &= *value;
        }
        return result;
    }
    // A restore or map load is a fresh observation, not a change event.
    std::optional<bool> entered(const Story &previous, Flag condition) const {
        if (stamp.generation != previous.stamp.generation || stamp.tick != previous.stamp.tick + 1)
            return {};
        auto was = previous.test(condition), now = test(condition);
        if (!was || !now)
            return {};
        return !*was && *now;
    }
    std::optional<Era> era() const {
        if (!stamp.generation)
            return {};
        if (*test(Milestone::secondGeneration))
            return Era::secondGeneration;
        return *test(Milestone::adulthood) ? Era::adulthood : Era::childhood;
    }
    std::optional<Route> spouse() const {
        if (!stamp.generation)
            return {};
        const bool b = *test(Milestone::biancaRoute), f = *test(Milestone::floraRoute);
        if (b && f)
            return {};
        return b ? Route::bianca : f ? (elderDaughter ? Route::debora : Route::flora) : Route::undecided;
    }
    std::optional<Route> route() const {
        if (!stamp.generation)
            return {};
        // The choice is committed before the married party is assembled.
        const bool b = *test(Milestone::biancaChosen) || *test(Milestone::biancaRoute);
        const bool f = *test(Milestone::floraChosen) || *test(Milestone::floraRoute);
        if ((b && f) || (!b && !f && (*test(Milestone::spouseChosen) || *test(Milestone::spouseJoined))))
            return {};
        return b ? Route::bianca : f ? (elderDaughter ? Route::debora : Route::flora) : Route::undecided;
    }
};
} // namespace bianca
