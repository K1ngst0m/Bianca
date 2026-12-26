#pragma once
#include <cstdint>

namespace bianca {
enum class Result { unresolved, victory, escape, defeat };
struct Outcome {
    Result result;
    uint32_t experience, gold;
    constexpr bool operator==(const Outcome &) const = default;
};

struct Rewards {
    unsigned experience = 1, gold = 1;
    static constexpr uint32_t scale(uint32_t value, unsigned times, uint32_t limit) {
        if (times < 2 || times > 8 || !value || value >= limit)
            return value;
        return value > limit / times ? limit : value * times;
    }
    constexpr Outcome apply(Outcome value) const {
        if (value.result == Result::victory) {
            value.experience = scale(value.experience, experience, 99999999);
            value.gold = scale(value.gold, gold, 9999999);
        }
        return value;
    }
};
} // namespace bianca
