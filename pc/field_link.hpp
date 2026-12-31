#pragma once
#include "rates.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace quickmenu {
enum class Command {
    none,
    resume,
    save,
    load,
    look,
    textures,
    crt,
    exp,
    gold,
    speed,
    encounters,
    drops,
    recruits,
    language,
    set_language,
    scale,
    sharp_2d,
    overscan,
    widescreen,
    ui_layout,
    fullscreen,
    confirm_button,
    keys,
    quit,
    sound,
    music,
    effects,
    text_speed,
    title,
    history,
    browse_save,
    browse_load,
    auto_save,
    reveal,
    screen_mode,
    fps,
    change_keys, // the main menu's entry that opens the keys page (the menu switches page by itself)
    key_edit,    // keys page: the highlighted line waits for a key (capturing() is true from now on)
    key_defaults, // keys page: put back the default keys (asked once, like Quit)
    portraits,
    font_style,
    travel_log,
    speaker_box,
    font_size,
    translation,
    invert_x,
    quick_action,
    item_icons,
    battle_portraits,
    portrait_frame
};

}

namespace controls {
// Only the game thread inspects live game state. SDL samples its verdict.
inline std::atomic<bool> exploring{}, quickAction{}, invertX{};
enum class Text { available, needDisc, needImport, external };
inline Text text = Text::needImport;
inline bool english = false;

// SDL axes are signed 16-bit. Negate in int so full left never wraps.
constexpr int horizontal(int raw, bool invert) { return invert ? -raw : raw; }

struct Interaction {
    bool swapped = false;
    std::uint16_t previous = 0, blocked = 0;

    std::uint16_t map(std::uint16_t buttons, bool swap, std::uint16_t confirm, std::uint16_t triangle) {
        // A held button must not become a new press when a conversation
        // starts or a menu closes. Other buttons, including Cancel, stay live.
        if (swapped != swap)
            blocked |= previous;
        swapped = swap;
        previous = buttons & (confirm | triangle);
        blocked &= previous;
        buttons &= ~blocked;
        if (swap && bool(buttons & confirm) != bool(buttons & triangle))
            buttons ^= confirm | triangle;
        return buttons;
    }
};
} // namespace controls

namespace field {
using C = quickmenu::Command;
// The window owns SDL and the user's configuration. Only the game thread
// reads or changes the field task, including the text and cursor buffers.
inline std::atomic<bool> shortcut{}, active{};
struct Values {
    std::string confirm_button;
    controls::Text text = controls::Text::needImport;
    bool english = false;
    int look = 0, scale = 1, sharp = 1, crop = 0, crt = -1, language = 0;
    bool wide = false, layout = false, full = false, capture = false, locked = false;
    enum Selection { unavailable, fixed, next, saved, installed, missing, importing, failed } status = unavailable;
    unsigned boosts[6]{1, 1, 1, rates::normal, rates::normal, rates::normal};
    struct Binding {
        std::string button, keys;
    };
    std::vector<Binding> bindings;
};
inline Values values;
inline std::mutex lock;
inline C command = C::none;
inline int argument = 0;
} // namespace field
