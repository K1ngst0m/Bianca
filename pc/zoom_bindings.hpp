#pragma once
// Window-thread bindings. Keyboard codes are physical SDL scancodes. A pad
// control is a button or a signed half-axis, optionally with a held modifier.
namespace zoom {
enum Column { primary, alternate, mouse, pad, columns };
enum Row { closer, farther, restore, enabled, reverse, speed, defaults, back, rows };
constexpr int button(int b) {
    return b + 1;
}
constexpr int axis(int a, bool positive) {
    return 64 + 2 * a + positive;
}
constexpr int axisIndex(int code) {
    return (code - 64) / 2;
}
constexpr int selectButton = button(SDL_CONTROLLER_BUTTON_BACK);
constexpr int speeds[]{25, 50, 75, 100, 125, 150, 175, 200};
struct Binding {
    int code = 0, modifier = 0;
    bool take = false; // User explicitly accepted an existing game binding.
    bool overlaps(Binding b) const {
        if (!code || !b.code)
            return false;
        if (!modifier || !b.modifier)
            return code == b.code || code == b.modifier || modifier == b.code;
        return (code == b.code && modifier == b.modifier) || (code == b.modifier && modifier == b.code);
    }
};
inline bool validPad(int c) {
    if (c > 0 && c <= SDL_CONTROLLER_BUTTON_MAX)
        return c != button(SDL_CONTROLLER_BUTTON_GUIDE);
    return c >= 64 && c < axis(SDL_CONTROLLER_AXIS_MAX, false) &&
           (axisIndex(c) < SDL_CONTROLLER_AXIS_TRIGGERLEFT || (c & 1));
}
inline bool valid(int col, Binding b) {
    const int c = b.code, m = b.modifier;
    if (!c)
        return !m;
    if (col != pad && m)
        return false;
    if (col == mouse)
        return (c >= keymap::kMouseLeft && c <= keymap::kMouseX2) || c == keymap::kWheelUp || c == keymap::kWheelDown;
    if (col != pad)
        return c > 0 && c < SDL_NUM_SCANCODES && !keymap::is_reserved(c) && c != SDL_SCANCODE_ESCAPE &&
               c != SDL_SCANCODE_G && c != SDL_SCANCODE_T && c != SDL_SCANCODE_F6 && c != SDL_SCANCODE_F7 &&
               c != SDL_SCANCODE_F10 && *SDL_GetScancodeName(SDL_Scancode(c));
    if (!validPad(c) || (m && (!validPad(m) || (m >= 64 && axisIndex(m) < SDL_CONTROLLER_AXIS_TRIGGERLEFT))) ||
        c == m || (m && c == selectButton))
        return false;
    if (m == selectButton || c == selectButton) {
        const int other = m == selectButton ? c : m;
        if (other == button(SDL_CONTROLLER_BUTTON_START) || other == button(SDL_CONTROLLER_BUTTON_Y) ||
            other == button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER) || other == button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))
            return false;
    }
    return true;
}
struct Config {
    Binding slots[3][columns]{
        {{SDL_SCANCODE_EQUALS},
         {SDL_SCANCODE_KP_PLUS},
         {keymap::kWheelUp},
         {axis(SDL_CONTROLLER_AXIS_RIGHTY, false), selectButton}},
        {{SDL_SCANCODE_MINUS},
         {SDL_SCANCODE_KP_MINUS},
         {keymap::kWheelDown},
         {axis(SDL_CONTROLLER_AXIS_RIGHTY, true), selectButton}},
        {{SDL_SCANCODE_0}, {SDL_SCANCODE_KP_0}, {}, {button(SDL_CONTROLLER_BUTTON_RIGHTSTICK), selectButton}}};
    bool active = true, inverted = false;
    int rate = 3;

    bool accepts(int row, int col, Binding b) const {
        if (!valid(col, b))
            return false;
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < columns; ++c)
                if ((row != r || col != c) && (col == pad) == (c == pad) && slots[r][c].overlaps(b))
                    return false;
        return true;
    }
    std::string encode() const {
        std::ostringstream out;
        out << "zoom-v1 " << active << ' ' << inverted << ' ' << rate << '\n';
        for (auto &row : slots) {
            for (auto b : row)
                out << b.code << ' ' << b.modifier << ' ' << b.take << ' ';
            out << '\n';
        }
        return out.str();
    }
    bool decode(std::istream &in) {
        std::string tag;
        Config next;
        if (!(in >> tag >> next.active >> next.inverted >> next.rate) || tag != "zoom-v1" || next.rate < 0 ||
            next.rate >= int(std::size(speeds)))
            return false;
        for (auto &row : next.slots)
            for (auto &b : row)
                if (!(in >> b.code >> b.modifier >> b.take))
                    return false;
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < columns; ++c)
                if (!next.accepts(r, c, next.slots[r][c]))
                    return false;
        *this = next;
        return true;
    }
};
inline Config config;
inline auto path(const std::string &keys) {
    return ps2::os::path(keys).parent_path() / "zoom.ini";
}
inline void load(const std::string &keys) {
    std::ifstream file(path(keys));
    config = {};
    if (file && !config.decode(file))
        std::fprintf(stderr, "[zoom] invalid zoom.ini, using defaults\n");
}
inline bool save(const std::string &keys, const Config &next) {
    auto bytes = next.encode();
    if (!ps2::os::replace_file(ps2::os::utf8(path(keys)), bytes.data(), bytes.size()))
        return false;
    config = next;
    return true;
}
inline bool assigned(const keymap::Config &keys, int code) {
    for (const auto &list : keys.inputs)
        if (std::find(list.begin(), list.end(), code) != list.end())
            return true;
    return false;
}
inline int action(const keymap::Config &keys, int code) {
    if (config.active && code)
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < pad; ++c) {
                auto b = config.slots[r][c];
                if (b.code == code && (b.take || !assigned(keys, code)))
                    return r;
            }
    return -1;
}
struct Pad {
    // Keep both inputs consumed until individually released, even when
    // the modifier is released first (notably Select + battle speed).
    std::array<bool, axis(SDL_CONTROLLER_AXIS_MAX, false)> used{};
    bool blocks(int c) const { return used[c]; }
    float sample(SDL_GameController *p, int code) const {
        if (!code || !p)
            return 0;
        if (code < 64)
            return SDL_GameControllerGetButton(p, SDL_GameControllerButton(code - 1)) ? 1.f : 0.f;
        int v = SDL_GameControllerGetAxis(p, SDL_GameControllerAxis(axisIndex(code)));
        if (!(code & 1))
            v = -v;
        return std::clamp((v - 8000) / 24767.f, 0.f, 1.f);
    }
    bool ownsButton(SDL_GameController *p, int c) const {
        for (auto &row : config.slots) {
            auto b = row[pad];
            if (b.modifier == c || (b.code == c && (!b.modifier || sample(p, b.modifier))))
                return true;
        }
        return false;
    }
    float read(SDL_GameController *p, Binding b) {
        if (b.modifier && !sample(p, b.modifier))
            return 0;
        // Select already has a delayed tap in poll_port. Other modifiers
        // are explicitly reassigned to zoom and must not also operate the game.
        if (b.modifier && b.modifier != selectButton)
            used[b.modifier] = true;
        const float value = sample(p, b.code);
        if (value) {
            used[b.code] = true;
            if (b.modifier)
                used[b.modifier] = true;
        }
        return value;
    }
    void release(SDL_GameController *p) {
        for (int i = 1; i < int(used.size()); ++i)
            if (used[i] && !sample(p, i))
                used[i] = false;
    }
    bool stick(int x) const {
        for (int i = axis(x, false); i <= axis(x + 1, true); ++i)
            if (used[i])
                return true;
        return false;
    }
};
inline Pad controller;
} // namespace zoom
