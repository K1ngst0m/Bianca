#pragma once
#include "runtime.hpp"

// Only the edition binding may touch the active tally. Leave every native
// level-up, eligibility, message and wallet check in the original program.
extern "C" void dq5_victory_rewards(unsigned tally) {
    bianca::Rewards rule{dq5_exp_multiplier(), dq5_gold_multiplier()};
    const auto bonus = bianca::runtime::port().bonus;
    if (rule.experience == 1)
        rule.experience = bonus.experience;
    if (rule.gold == 1)
        rule.gold = bonus.gold;
    auto &port = bianca::runtime::port();
    // Bottega Pixel v1.3 multiplies and caps both amounts immediately
    // before this hook. A live Select+R1 setting takes precedence until
    // the player returns it to 1x. Leave both saved profiles untouched.
    static const bool italian = ps2::os::env("DQ5_LANGUAGE") == "it";
    if (italian && ps2::ld8(0x6ead91)) rule = {1, 1};
    if (rule.experience == 1 && rule.gold == 1 && !port.client)
        return;
    const bianca::Outcome base{bianca::Result::victory, ps2::ld32(tally + 36), ps2::ld32(tally + 40)};
    const auto adjusted = rule.apply(base);
    if (port.client)
        port.battle.award({base, adjusted});
    if (base.experience != adjusted.experience)
        ps2::st32(tally + 36, adjusted.experience);
    if (base.gold != adjusted.gold)
        ps2::st32(tally + 40, adjusted.gold);
}
