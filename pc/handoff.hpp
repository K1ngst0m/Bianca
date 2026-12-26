#pragma once
// Steam's gamepad UI can still be closing its overlay when it sends
// the quit request. Keep the last surface mapped and responsive through
// that transition. Game, audio and card writes are already stopped here.
static void finish_window() {
#ifdef __linux__
    if (!closing_from_steam)
        return;
    constexpr Uint32 handoff_ms = 1500;
    while (SDL_GetTicks() - close_started < handoff_ms) {
        SDL_PumpEvents();
        SDL_Delay(10);
    }
    std::fprintf(stderr, "[exit] Steam window handoff after %u ms\n", SDL_GetTicks() - close_started);
#endif
}
