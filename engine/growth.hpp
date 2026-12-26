#pragma once
#include "field_math.hpp"
#include "session.hpp"
#include <cstring>

namespace bianca {
enum class Attribute { hp, mp, strength, agility, resilience, wisdom, luck };
// One resident growth table per template. The table carries differences,
// not absolute XP or the final stats of a particular adventure log.
class Growth {
    using Stats = std::array<uint8_t, 7>;
    Stats base{};
    struct Row {
        int32_t second{};
        Stats increments{};
    };
    std::array<Row, 100> rows{};
    bool loaded{};

  public:
    Stamp stamp{};
    unsigned character{};
    // A missing table has no natural level thresholds. This is distinct
    // from a corrupt table, which fails the session query.
    bool available() const { return loaded; }
    static constexpr unsigned bytes = 1208;
    bool load(std::span<const uint8_t> data) {
        *this = {};
        if (data.size() != bytes)
            return false;
        std::memcpy(base.data(), data.data(), 7);
        for (unsigned j = 0; j < rows.size(); ++j) {
            auto p = data.data() + 8 + j * 12;
            uint32_t value =
                uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
            rows[j].second = std::bit_cast<int32_t>(value);
            std::memcpy(rows[j].increments.data(), p + 4, 7);
        }
        loaded = true;
        return true;
    }
    std::optional<unsigned> threshold(unsigned level) const {
        if (!loaded || !level || level > 100)
            return {};
        int64_t xp = 0, step = 0;
        for (unsigned i = 1; i < level; ++i) {
            step += rows[i - 1].second;
            xp += step;
        }
        if (xp < 0 || xp > INT32_MAX)
            return {};
        return unsigned(xp);
    }
    std::optional<unsigned> remaining(unsigned level, unsigned cap, unsigned currentXP) const {
        if (level >= cap)
            return {};
        auto target = threshold(level + 1);
        if (!target || !*target)
            return {};
        return *target > currentXP ? *target - currentXP : 0u;
    }
    struct Gain {
        unsigned reference{}, nominal{}, increase{};
        bool usesDraw() const { return nominal != 0; }
    };
    // Use the current level before promotion. This is a single proposed
    // increase before the attribute's storage cap is applied.
    std::optional<Gain> gain(unsigned level, Attribute stat, unsigned current, uint32_t draw) const {
        if (!loaded || level == 0 || level >= rows.size() || unsigned(stat) >= base.size() || current > 65535)
            return {};
        const unsigned index = unsigned(stat), amount = rows[level].increments[index];
        unsigned reference = base[index];
        for (unsigned j = 0; j <= level; ++j)
            reference += rows[j].increments[index];
        auto add = detail::fieldAdd;
        auto trunc = detail::fieldRound;
        float noise = amount ? trunc(double((draw & 0xffffffu) % (50000u * amount)) / 100000) : 0;
        float value = add(add(.75f * amount, noise), float(current));
        float lower = .75f * reference, upper = 1.5f * reference + 15.f;
        if (stat == Attribute::hp || stat == Attribute::strength) {
            upper = std::min(add(15.f, trunc(double(1.3f) * reference)), reference + 60.f);
            lower = std::max(trunc(double(.86f) * reference), reference - 30.f);
        }
        if (value > add(15.f, upper))
            value = upper;
        else
            value = std::max({value, lower, float(current)});
        unsigned after = unsigned(add(value, .5f));
        return Gain{reference, amount, after > current ? after - current : 0};
    }
};
} // namespace bianca
