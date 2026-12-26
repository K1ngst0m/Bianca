#pragma once

// Session options are independent of memory cards and save states. Only the
// window thread changes these values. The simulation reads them while running.
extern "C" unsigned dq5_boost(unsigned index, int step) {
    static constexpr const char *names[] = {"DQ5_EXP_MULTIPLIER", "DQ5_GOLD_MULTIPLIER", "DQ5_GAME_SPEED",
                                            rates::variables[0],  rates::variables[1],   rates::variables[2]};
    static const auto initial = [](unsigned i) -> unsigned {
        const auto s = ps2::os::env(names[i]);
        if (i >= 3) {
            if (s.empty())
                return rates::normal;
            auto rate = rates::parse(s);
            if (rate < rates::choices.size())
                return rate;
            std::fprintf(stderr, "[boosts] invalid rate for %s\n", names[i]);
            std::exit(2);
        }
        if (s.empty())
            return 1;
        if (s.size() != 1 || s[0] < '1' || s[0] > '8') {
            std::fprintf(stderr, "[boosts] %s must be 1..8\n", names[i]);
            std::exit(2);
        }
        return s[0] - '0';
    };
    static std::atomic<unsigned> values[] = {initial(0), initial(1), initial(2),
                                             initial(3), initial(4), initial(5)};
    if (index >= std::size(values))
        return 1;
    auto n = values[index].load(std::memory_order_relaxed);
    if (step) {
        if (index < 3) {
            n = (n + (step < 0 ? 6 : 8)) % 8 + 1;
            std::fprintf(stderr, "[boosts] %s=%u\n", names[index], n);
        } else {
            n = (n + (step < 0 ? rates::maximum : 1)) % rates::choices.size();
            std::fprintf(stderr, "[boosts] %s=%s\n", names[index], rates::choices[n].data());
        }
        values[index].store(n, std::memory_order_relaxed);
    }
    return n;
}
extern "C" unsigned dq5_exp_multiplier() {
    return dq5_boost(0, 0);
}
extern "C" unsigned dq5_gold_multiplier() {
    return dq5_boost(1, 0);
}
extern "C" bool dq5_encounter(bool original, unsigned limit, unsigned roll, unsigned quotient) {
    return rates::encounter(dq5_boost(3, 0), original, limit, roll, quotient);
}
extern "C" unsigned dq5_reward_roll(unsigned kind, unsigned roll, unsigned quotient, unsigned range) {
    return rates::reward(dq5_boost(3 + kind, 0), roll, quotient, range, kind);
}
