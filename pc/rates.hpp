#pragma once
#include <array>
#include <bit>
#include <cstdint>
#include <string_view>
#include <string>

namespace rates {
inline constexpr std::array<std::string_view, 9> choices{"0", "0.25", "0.5", "1", "2", "4", "8", "16", "max"};
inline constexpr const char *flags[]{"--encounter-rate", "--drop-rate", "--recruit-rate"};
inline constexpr const char *variables[]{"DQ5_ENCOUNTER_RATE", "DQ5_DROP_RATE", "DQ5_RECRUIT_RATE"};
inline constexpr unsigned normal = 3;
inline constexpr unsigned maximum = choices.size() - 1;

inline std::string display(unsigned rate) {
    return rate == maximum ? "100%" : std::string(choices[rate < maximum ? rate : normal]) + "x";
}

constexpr unsigned parse(std::string_view text) {
    for (unsigned i = 0; i < choices.size(); ++i)
        if (choices[i] == text) return i;
    return choices.size();
}

// A roll is the remainder of a random draw. Use the quotient from that
// same division to subdivide winning buckets for fractional rates.
constexpr bool wins(unsigned rate, unsigned roll, unsigned quotient, unsigned winners) {
    if (!rate || !winners) return false;
    if (rate == maximum) return true;
    if (rate == normal || rate > maximum) return roll < winners;
    if (rate < normal)
        return (std::uint64_t(roll) << (normal - rate)) + (quotient & ((1u << (normal - rate)) - 1)) < winners;
    return roll < (std::uint64_t(winners) << (rate - normal));
}

// The original comparison is inclusive and happens after the minimum
// walking distance. Never bypass safe areas or touch scripted battles.
inline bool encounter(unsigned rate, bool original, unsigned limitBits, unsigned rollBits, unsigned quotient) {
    if (rate == normal) return original;
    const float limit = std::bit_cast<float>(limitBits);
    const float roll = std::bit_cast<float>(rollBits);
    if (!(limit >= 0 && limit < 16777216 && roll >= 0 && roll < 16777216)) return original;
    return wins(rate, unsigned(roll), quotient, unsigned(limit) + 1);
}

// Item drops accept remainder 0. Recruitment accepts 0 and 1. Keep
// guarantees, invalid entries and the original winning result intact.
constexpr unsigned reward(unsigned rate, unsigned roll, unsigned quotient, unsigned range, unsigned winners) {
    if (rate == normal || range <= winners || roll >= range) return roll;
    if (wins(rate, roll, quotient, winners)) return roll < winners ? roll : 0;
    return roll < winners ? winners : roll;
}
} // namespace rates
