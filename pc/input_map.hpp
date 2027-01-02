#pragma once
#include "zoom_bindings.hpp" // v1 import
namespace mapping {
namespace L = books::labels;
enum Action {
    help = keymap::Help,
    settings,
    zoomIn,
    zoomOut,
    reset,
    party,
    travel,
    history,
    saveList,
    loadList,
    reveal,
    fast,
    filter,
    crt,
    instantSave,
    instantLoad,
    report,
    fullscreen,
    up,
    down,
    left,
    right,
    accept,
    cancel,
    prev,
    next,
    close,
    count
};
constexpr const char *names[] = {"help",     "settings",  "zoom-in",      "zoom-out",     "zoom-reset", "party",
                                 "travel",   "history",   "save-list",    "load-list",    "reveal",     "fast",
                                 "filter",   "crt",       "instant-save", "instant-load", "report",     "fullscreen",
                                 "menu-up",  "menu-down", "menu-left",    "menu-right",   "accept",     "cancel",
                                 "previous", "next",      "close"};
static_assert(std::size(names) == count - help);
constexpr L::Id labels[] = {
    L::keys,        L::settingsMenu, L::zoomIn,    L::zoomOut,      L::zoomHome, L::partyKey, L::travelBook,
    L::diary,       L::save,         L::load,      L::revealKey,    L::fastKey,  L::look,     L::crt,
    L::instantSave, L::instantLoad,  L::reportKey, L::full,         L::up,       L::down,     L::left,
    L::right,       L::acceptKey,    L::cancelKey, L::previousPage, L::nextPage, L::closeKey};
static_assert(std::size(labels) == count - help);
inline const char *name(int i) {
    return i < help ? keymap::action_name(i) : names[i - help];
}
constexpr int base = 2000;
constexpr int btn(int i) {
    return base + zoom::button(i);
}
constexpr int ax(int i, bool pos) {
    return base + zoom::axis(i, pos);
}
constexpr int select = btn(SDL_CONTROLLER_BUTTON_BACK), start = btn(SDL_CONTROLLER_BUTTON_START);
inline int device(int k) {
    return k >= base ? 2 : k >= 1000 ? 1 : 0;
}
struct Bind {
    int key = 0, mod = 0;
    bool operator==(const Bind &) const = default;
    bool valid() const {
        auto plain = [](int k) {
            return k >= base ? zoom::validPad(k - base) || k == btn(SDL_CONTROLLER_BUTTON_GUIDE)
                             : (k >= 1000 ? zoom::valid(zoom::mouse, {k})
                                          : k > 0 && k < SDL_NUM_SCANCODES && *SDL_GetScancodeName(SDL_Scancode(k)));
        };
        return plain(key) &&
               (!mod || (mod != key && device(mod) == device(key) && plain(mod) &&
                         (device(mod) == 0 ? (mod >= SDL_SCANCODE_LCTRL && mod <= SDL_SCANCODE_RGUI)
                                           : device(mod) == 2 && (mod < base + 64 || mod >= ax(4, false)))));
    }
    bool same(Bind b) const { return *this == b || (mod && mod == b.key && key == b.mod); }
};
using List = std::vector<Bind>;
struct Layout {
    std::array<List, count> keys;
    std::array<bool, count> custom{};
    bool live = true, invert = false, flip = false, quick = false;
    int speed = 3;
    List get(int i) const {
        if (i < up || custom[i])
            return keys[i];
        if (i <= right) {
            List v = keys[i - up];
            for (auto b : keys[i - up + 4])
                v.push_back(b);
            return v;
        }
        if (i == accept || i == cancel)
            return keys[i == accept ? keymap::Circle : keymap::Cross];
        return keys[i];
    }
    void edit(int i) {
        if (i >= up && !custom[i])
            keys[i] = get(i);
        custom[i] = true;
    }
    int conflict(int i, Bind b) const {
        for (int j = 0; j < count; j++) {
            if (j == i || (i >= up) != (j >= up))
                continue;
            for (auto x : get(j))
                if (x.same(b))
                    return j;
        }
        return -1;
    }
    std::string encode() const {
        std::ostringstream f;
        f << "bianca-controls 1 " << live << ' ' << invert << ' ' << speed << ' ' << flip << ' ' << quick << '\n';
        for (int i = 0; i < count; i++) {
            f << name(i) << ' ' << custom[i] << ' ' << keys[i].size();
            for (auto b : keys[i])
                f << ' ' << b.key << ' ' << b.mod;
            f << '\n';
        }
        return f.str();
    }
    bool decode(std::istream &f) {
        Layout n;
        std::string tag;
        int version;
        if (!(f >> tag >> version >> n.live >> n.invert >> n.speed >> n.flip >> n.quick) || tag != "bianca-controls" ||
            version != 1 || unsigned(n.speed) >= std::size(zoom::speeds))
            return false;
        for (int i = 0; i < count; i++) {
            int size;
            if (!(f >> tag >> n.custom[i] >> size) || tag != name(i) || unsigned(size) > 128)
                return false;
            for (int j = 0; j < size; j++) {
                Bind b;
                if (!(f >> b.key >> b.mod) || !b.valid())
                    return false;
                n.keys[i].push_back(b);
            }
        }
        *this = std::move(n);
        return true;
    }
};
inline Layout factory(const keymap::Config &old, bool south) {
    Layout l;
    auto &k = l.keys;
    for (int i = 0; i < keymap::ActionCount; i++)
        for (auto key : old.inputs[i])
            k[i].push_back({key});
    int buttons[] = {11, 12, 13, 14, -1, -1, -1, -1, -1, -1, -1, -1, south ? 1 : 0, south ? 0 : 1,
                     2,  3,  9,  10, -1, -1, 7,  8,  6,  4};
    for (int i = 0; i < 24; i++)
        if (buttons[i] >= 0)
            k[i].push_back({btn(buttons[i])});
    for (int i = 0; i < 8; i++)
        k[4 + i].push_back({ax((i / 2) ^ 1, i % 2)});
    k[keymap::L2].push_back({ax(4, true)});
    k[keymap::R2].push_back({ax(5, true)});
    auto add = [&](int i, Bind b) {
        if (l.conflict(i, b) < 0 && std::find(k[i].begin(), k[i].end(), b) == k[i].end())
            k[i].push_back(b);
    };
    add(settings, {SDL_SCANCODE_F1});
    add(settings, {start, select});
    add(settings, {btn(5)});
    int hot[] = {SDL_SCANCODE_T,  SDL_SCANCODE_G,  SDL_SCANCODE_F10, SDL_SCANCODE_F6, SDL_SCANCODE_F7, 0,
                 SDL_SCANCODE_F4, SDL_SCANCODE_F2, SDL_SCANCODE_F3,  SDL_SCANCODE_F5, SDL_SCANCODE_F8, SDL_SCANCODE_F9,
                 SDL_SCANCODE_F11};
    for (int i = party; i <= fullscreen; i++)
        if (hot[i - party])
            add(i, {hot[i - party]});
    k[party].push_back({btn(7)});
    k[history].push_back({btn(3), select});
    k[saveList].push_back({btn(9), select});
    k[loadList].push_back({btn(10), select});
    k[reveal] = k[keymap::R2];
    k[prev] = {{SDL_SCANCODE_PAGEUP}, {keymap::kWheelUp}};
    k[next] = {{SDL_SCANCODE_PAGEDOWN}, {keymap::kWheelDown}};
    k[close] = {{btn(6)}, {btn(5)}};
    zoom::Config z;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < zoom::columns; c++) {
            auto b = z.slots[r][c];
            if (b.code)
                add(zoomIn + r, {b.code + (c == zoom::pad ? base : 0), b.modifier ? base + b.modifier : 0});
        }
    return l;
}
inline Layout layout;
inline std::filesystem::path file;
inline std::vector<std::pair<std::string, Layout>> imports;
inline bool migrate = false;
inline void publish() {
    controls::invertX = layout.flip;
    controls::quickAction = layout.quick;
    for (int i = 0; i < keymap::ActionCount; i++) {
        auto &v = g_keys.inputs[i];
        v.clear();
        for (auto b : layout.keys[i])
            if (!b.mod && b.key < base)
                v.push_back(b.key);
    }
    prompt_keys();
    for (int i = 0; i < 6; i++) {
        unsigned symbol = 0;
        for (auto b : layout.keys[keymap::Cross + i])
            if (b.key >= base) {
                int n = b.key - base - 1;
                if (n >= 0 && n <= 3)
                    symbol = 256 + n;
                else if (n == 9 || n == 10)
                    symbol = 260 + n - 9;
                else if (n >= 4 && n <= 8)
                    symbol = 268 + n - 4;
                else if (n >= 11 && n <= 14)
                    symbol = 273 + n - 11;
                else if (b.key >= ax(0, false) && b.key < ax(4, false))
                    symbol = 277 + b.key - ax(0, false);
                else if (b.key == ax(4, true) || b.key == ax(5, true))
                    symbol = 285 + zoom::axisIndex(b.key - base) - 4;
                break;
            }
        prompts::mapped[i] = symbol;
    }
}
inline bool save(Layout l) {
    auto data = l.encode();
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    if (ec || !ps2::os::replace_file(ps2::os::utf8(file), data.data(), data.size()))
        return false;
    layout = std::move(l);
    migrate = false;
    publish();
    return true;
}
inline void confirmChoice(bool south) {
    auto n = layout;
    if (!n.custom[keymap::Circle] && !n.custom[keymap::Cross]) {
        for (int a : {keymap::Circle, keymap::Cross})
            for (auto &b : n.keys[a])
                if (b.key == btn(0) || b.key == btn(1))
                    b.key = btn((a == keymap::Circle) == south ? 0 : 1);
        save(n);
    }
}
inline void load() {
    namespace fs = std::filesystem;
    const auto keys = ps2::os::path(g_keys_path);
    auto root = ps2::os::env("BIANCA_CONTROLS");
    file = root.empty() ? keys.parent_path() / "controls.ini" : ps2::os::path(root);
    auto normal = factory(keymap::defaults(), prompts::south);
    layout = normal;
    imports.clear();
    auto legacy = [&](fs::path src, std::string label) {
        keymap::Config old = keymap::defaults();
        std::vector<std::string> warnings;
        std::ifstream f(src);
        if (f)
            keymap::parse(std::string(std::istreambuf_iterator<char>(f), {}), old, warnings);
        Layout l = factory(old, prompts::south);
        std::ifstream prefs(src.parent_path() / "preferences.ini");
        std::string key;
        int orig, value;
        while (prefs >> key >> orig >> value)
            if (orig == 0 && value == 1) {
                if (key == "invert-x")
                    l.flip = true;
                if (key == "quick-action")
                    l.quick = true;
            }
        zoom::Config z;
        std::ifstream zoomFile(zoom::path(ps2::os::utf8(src)));
        if (zoomFile && z.decode(zoomFile)) {
            l.live = z.active;
            l.invert = z.inverted;
            l.speed = z.rate;
            for (int r = 0; r < 3; r++)
                l.keys[zoomIn + r].clear();
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < zoom::columns; c++) {
                    auto b = z.slots[r][c];
                    if (!b.code)
                        continue;
                    Bind a{b.code + (c == zoom::pad ? base : 0), b.modifier ? base + b.modifier : 0};
                    int j = l.conflict(zoomIn + r, a);
                    if (j >= 0 && !b.take)
                        continue;
                    if (j >= 0)
                        std::erase(l.keys[j], a);
                    l.keys[zoomIn + r].push_back(a);
                }
        }
        if (l.encode() == normal.encode())
            return;
        for (auto &v : imports)
            if (v.second.encode() == l.encode())
                return;
        imports.emplace_back(label, l);
    };
    legacy(keys, "Current");
    auto scan = ps2::os::env("BIANCA_LAYOUT_ROOT");
    if (!scan.empty()) {
        auto dir = ps2::os::path(scan);
        std::error_code ec;
        for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            auto path = it->path();
            if (it.depth() > 5 || path.filename() == "layouts")
                it.disable_recursion_pending();
            if (path.filename() == "keys.ini" && path != keys && !it->is_symlink(ec)) {
                auto n = ps2::os::utf8(path.parent_path().lexically_relative(dir));
                legacy(path, n.substr(0, 20));
            }
        }
    }
    std::ifstream f(file);
    if (f && layout.decode(f)) {
        publish();
        return;
    }
    if (f.is_open())
        std::fprintf(stderr, "[controls] invalid controls.ini, using previous settings\n");
    if (keys.parent_path().filename() == "layouts") {
        std::ifstream imported(keys);
        if (imported && layout.decode(imported)) {
            save(layout);
            publish();
            return;
        }
    }
    if (imports.size() == 1)
        layout = imports.front().second;
    migrate = imports.size() > 1;
    if (!migrate && !f.is_open() && !file.empty())
        save(layout);
    publish();
}
} // namespace mapping
namespace mapping {
static float raw(int);
static bool nativeMenu();
static bool suppressed(int);
static std::array<Uint32, base + 80> tapUntil{}, modifierSince{};
static float level(int i) {
    int target = i;
    if (nativeMenu() || controls::commandOpen) {
        if (i < 4 && layout.custom[up + i])
            target = up + i;
        if (i >= 4 && i < 8 && layout.custom[up + i - 4])
            return 0;
        if (i == keymap::Circle && layout.custom[accept])
            target = accept;
        if (i == keymap::Cross && layout.custom[cancel])
            target = cancel;
    }
    float v = 0;
    for (auto b : layout.keys[target]) {
        if (b.key == 1000 && books::view().page == books::home)
            continue;
        if (!b.mod && suppressed(b.key))
            continue;
        if (!b.mod && (nativeMenu() || controls::commandOpen) && target < help) {
            bool taken = false;
            for (int nav = up; nav <= cancel; nav++)
                if (layout.custom[nav])
                    for (auto key : layout.keys[nav])
                        if (key == b)
                            taken = true;
            if (taken)
                continue;
        }
        if (!b.mod && modifierSince[b.key] && SDL_GetTicks() - modifierSince[b.key] < 250)
            continue;
        if (!b.mod && tapUntil[b.key] && !SDL_TICKS_PASSED(SDL_GetTicks(), tapUntil[b.key])) {
            v = 1;
            continue;
        }
        if (b.mod && !raw(b.mod))
            continue;
        if (b.key >= ax(0, false) && g_pads[0]) {
            int index = zoom::axisIndex(b.key - base);
            int value = SDL_GameControllerGetAxis(g_pads[0], SDL_GameControllerAxis(index));
            if (!(b.key & 1))
                value = -value;
            if (i >= keymap::LeftUp && i <= keymap::RightRight && index < 4)
                v = std::max(v, value / 32767.f);
            else
                v = std::max(v, raw(b.key));
        } else
            v = std::max(v, raw(b.key));
    }
    return v;
}
} // namespace mapping
