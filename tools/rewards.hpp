#pragma once

#include "ps2/generated.hpp"

extern "C" unsigned dq5_exp_multiplier();
extern "C" unsigned dq5_gold_multiplier();

// Match the two independent limits used by the game's victory tally.
// Preserve zero, out-of-range values (including signed sentinels) and 1x.
static inline void dq5_scale_tally(unsigned address, unsigned multiplier, unsigned limit) {
    if (multiplier < 2 || multiplier > 8) return;
    const unsigned value = ps2::ld32(address);
    if (value == 0 || value >= limit) return;
    ps2::st32(address, value > limit / multiplier ? limit : value * multiplier);
}

// Once per victory, after all enemy groups have been counted. The game
// still handles the message, party eligibility, level-ups and wallet cap.
static inline void dq5_victory_rewards(unsigned tally) {
    dq5_scale_tally(tally + 36u, dq5_exp_multiplier(), 99999999u);
    dq5_scale_tally(tally + 40u, dq5_gold_multiplier(), 9999999u);
}
