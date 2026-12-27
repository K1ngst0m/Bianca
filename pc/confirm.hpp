#pragma once
#include "prompts.hpp"

// The window thread owns the picker. Only the committed mapping is shared
// with the renderer. These are physical positions, independent of glyphs.
namespace confirm {
enum Button { none, bottom, right };
struct Picker {
    bool open = false, asked = false, failed = false;
    Button pending = none;
    unsigned held = 0;

    void begin(unsigned alreadyDown) {
        open = asked = true;
        held = alreadyDown;
        pending = none;
        failed = false;
    }
    void close() {
        open = failed = false;
        pending = none;
    }
    // Only a second, separate press of the same button can commit. The
    // opposite button always goes back to the undecided state.
    bool press(Button key, bool down) {
        if (!open || key == none) return false;
        const unsigned mask = 1u << key;
        if (!down) {
            held &= ~mask;
            return false;
        }
        const bool overlap = held != 0;
        held |= mask;
        if (overlap) return false;
        failed = false;
        if (pending == key) return true;
        pending = pending == none ? key : none;
        return false;
    }
};
inline Picker picker;
// The window thread owns the acknowledgement, independent of input mapping.
enum Alert { clear, unreadable, conflict, storage, changedCard, failedExit };
inline Alert alert = clear;
inline bool connected = false, ps = false;
inline Button selected() { return prompts::south ? bottom : right; }
inline const char *symbol() {
    if (!connected) return "-";
    if (ps) return selected() == bottom ? "\x81\x7e" : "\x81\x9b";
    return selected() == bottom ? "A" : "B";
}
} // namespace confirm
