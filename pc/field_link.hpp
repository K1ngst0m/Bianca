#pragma once
#include "rates.hpp"
#include <atomic>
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
    font_size
};

}

namespace field {
using C = quickmenu::Command;
// The window owns SDL and the user's configuration. Only the game thread
// reads or changes the field task, including the text and cursor buffers.
inline std::atomic<bool> shortcut{}, active{};
struct Values {
    std::string confirm_button;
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
