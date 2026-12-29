#pragma once
#include <cstdlib>
#include "desk.hpp"
#include <atomic>
#include <cstdint>

namespace books {
enum Page : unsigned { game, home, name, list, load, save, scan, erase, saved, deleted, error, church, repair };
enum Action : unsigned { resume, select, create, manage, settings, leave };
struct View {
    unsigned page, item, latest, empty, message;
    unsigned row = 0, choice = 0; // one-based cursors, zero hides a cursor
    constexpr std::uint64_t pack() const {
        return page | (item << 8) | (latest << 12) | (empty << 18) | (message << 24) | (std::uint64_t(row) << 32) |
               (std::uint64_t(choice) << 40);
    }
    static constexpr View from(std::uint64_t value) {
        const auto lo = unsigned(value);
        return {lo & 255,
                lo >> 8 & 7,
                lo >> 12 & 63,
                lo >> 18 & 63,
                lo >> 24,
                unsigned(value >> 32) & 255,
                unsigned(value >> 40)};
    }
    bool journal() const { return page == list && message != 12; }
    bool manager() const { return page == home && message >= 200 && message <= 209; }
    bool story() const { return page == home && item == create && choice; }
    bool parent() const { return journal() || (page == scan && (item == select || item == manage)); }
};
// The PC commands and disc-rendered book share the same 512 x 448 grid.
// In compatibility mode the pair fits inside the 4:3 area at its original aspect.
struct Layout {
    static constexpr int left = 32, top = 18, split = 184, end = 480;
    static constexpr int width = split - left - 5;
    // The field message uses 480 units of the original 512-wide canvas.
    static constexpr int messageWidth = 480 * 3 / 4;
    static constexpr int messageInset = (512 - messageWidth) / 2;
    static constexpr int journalWidth = end - split;
    static constexpr int rowCenter(int row) { return top + 41 + 23 * row; }
    static constexpr int x16(int raw) { return split * 16 + (raw - 16 * 16) * journalWidth / 480; }
    static constexpr int y16(int raw, bool wide) { return wide ? raw : 56 * 16 + raw * 3 / 4; }
};
inline constexpr unsigned missingExpansion = 255;
inline std::atomic<unsigned> restingCards{};
inline std::atomic<std::uint64_t> display{};
inline std::atomic<unsigned> request{}, pointer{};
inline std::atomic<bool> restart{}, editing{}, hasSession{};
inline constexpr unsigned openSession = 7;
// Gameplay speed never changes the boot movies or their soundtrack.
inline std::atomic<bool> opening{true};
// Set by the game thread when a restored field owns the camera. The
// renderer acknowledges the first visible part of the fade from black.
enum class Arrival { idle, waiting, visible };
inline std::atomic<Arrival> arrival{};
inline bool enabled() {
    static const bool value = [] {
        const char *s = std::getenv("DQ5_PC_MENU");
        return s && *s == '1';
    }();
    return value;
}
inline View view() { return View::from(display.load()); }
inline bool selectable(unsigned row, const View &v) {
    if (v.manager() || (row==manage && desk::catalog().enabled)) return true;
    if (v.story())
        return row < 2;
    if (row == resume && hasSession) return true;
    if (row == create)
        return v.empty;
    return (row != resume && row != select && row != manage) || v.latest;
}
inline std::atomic<unsigned> audio[4] = {0, 3, 1, 3};
void configure(unsigned index, int step);
void tick();
void reset();
} // namespace books
