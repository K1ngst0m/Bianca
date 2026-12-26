#pragma once
// Decide how many ticks to schedule. Never modify the guest clock.
struct Pace {
    unsigned requested, divisor;
};
static Pace update_speed() {
    // Change host pacing only, never the game's clock, input or turn logic.
    const unsigned requested = books::enabled() && books::opening ? 1 : dq5_boost(2, 0);
    const bool battle = requested == 1 && (g_battle_key.load() || g_battle_r3.load()) && dq5_in_battle();
    const unsigned page = books::view().page;
    const bool waiting = page == books::save || page == books::erase || page == books::church;
    const unsigned divisor = waiting                                ? std::max(requested, 4u)
                             : page != books::game || field::active ? 1
                             : battle                               ? 2
                                                                    : requested;
    if (divisor != g_speed.load()) {
        music::stream.accelerated = divisor > 1;
        music::speed = divisor;
        g_speed.store(divisor);
        g_last = 0;
        std::fprintf(stderr, "[pace] %s %ux at frame %llu\n", battle ? "battle" : "game", divisor,
                     static_cast<unsigned long long>(ps2::frames_run()));
    }
    return {requested, divisor};
}
