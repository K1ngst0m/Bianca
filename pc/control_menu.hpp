#pragma once
#include "setting_values.hpp"
namespace mapping {
using C = quickmenu::Command;
enum Page {
    root,
    picture,
    screen,
    camera,
    text,
    art,
    controlsPage,
    game,
    camKeys,
    extras,
    systemKeys,
    nav,
    padOpts,
    audio,
    boost,
    language,
    records,
    slots,
    conflict,
    confirm,
    importPage,
    rescue
};
enum Kind {
    child,
    setting,
    action,
    slot,
    back,
    enable,
    invert,
    rate,
    follow,
    clear,
    swap,
    replace,
    resetAll,
    loadOld,
    approve
};
struct Item {
    L::Id label;
    Kind kind;
    int id = 0;
    std::string ascii{};
};
struct Frame {
    Page page = root;
    int row = 0;
};
struct Editor {
    std::vector<Frame> stack{{}};
    int selected = 0, index = 0, first = 0, other = -1;
    bool listening = false, recovery = false;
    Bind pending{};
    Item question{};
    L::Id notice = L::none;
    struct Hit {
        int x, y, w, h, depth, row;
    };
    std::vector<Hit> hits;
    Frame &current() { return stack.back(); }
    void push(Page p) { stack.push_back({p}); }
};
static Editor editor;
inline Item actionItem(int i) {
    if (i < 16)
        return {L::Id(L::up + i), action, i};
    if (i >= help)
        return {labels[i - help], action, i};
    return {L::ascii, action, i, keymap::action_label(i)};
}
static std::vector<Item> items(Page p, bool title) {
    auto &e = editor;
    std::vector<Item> v;
    auto opt = [&](L::Id l, C c) { v.push_back({l, setting, int(c)}); };
    auto group = [&](L::Id l, Page q) { v.push_back({l, child, q}); };
    auto actions = [&](int a, int b) {
        for (int i = a; i <= b; i++)
            v.push_back(actionItem(i));
    };
    switch (p) {
    case root:
        group(L::video, picture);
        if (title)
            group(L::defaults, audio);
        else if (field::active || (books::enabled() && controls::canMix))
            opt(L::audioMenu, C::sound);
        group(L::controlMenu, controlsPage);
        group(L::aid, boost);
        group(L::lang, language);
        if (!title) {
            group(L::snapshots, records);
            opt(L::title, C::title);
        }
        opt(L::quit, C::quit);
        break;
    case picture:
        group(L::screenMenu, screen);
        group(L::cameraKeys, camera);
        group(L::textMenu, text);
        group(L::artMenu, art);
        break;
    case screen:
    case camera:
    case text:
    case art:
        for (auto o : options::picture) {
            auto c = o.command;
            auto page = c == C::camera_zoom ? camera
                        : c == C::font_style || c == C::font_size || c == C::speaker_box || c == C::ui_layout ||
                                c == C::sharp_2d
                            ? text
                        : c == C::portraits || c == C::battle_portraits || c == C::item_icons || c == C::portrait_frame
                            ? art
                            : screen;
            if (page == p)
                opt(o.label, c);
        }
        if (p == camera)
            group(L::zoomControls, camKeys);
        break;
    case controlsPage:
        group(L::gameKeys, game);
        group(L::zoomControls, camKeys);
        group(L::extraKeys, extras);
        group(L::hotKeys, systemKeys);
        group(L::menuKeys, nav);
        group(L::padOptions, padOpts);
        if (!imports.empty())
            group(L::oldKeys, importPage);
        v.push_back({L::restore, resetAll});
        break;
    case game:
        actions(0, help - 1);
        break;
    case camKeys:
        actions(zoomIn, reset);
        v.push_back({L::zoomEnabled, enable});
        v.push_back({L::zoomReverse, invert});
        v.push_back({L::zoomRate, rate});
        opt(L::invertX, C::invert_x);
        break;
    case extras:
        actions(party, fast);
        break;
    case systemKeys:
        actions(help, settings);
        actions(filter, fullscreen);
        break;
    case nav:
        actions(up, close);
        break;
    case padOpts:
        opt(L::confirmButton, C::confirm_button);
        opt(L::invertX, C::invert_x);
        opt(L::quickAction, C::quick_action);
        break;
    case audio:
        for (auto o : options::audio)
            opt(o.label, o.command);
        break;
    case boost:
        for (auto o : options::boosts)
            opt(o.label, o.command);
        break;
    case language:
        opt(L::lang, C::language);
        opt(L::translation, C::translation);
        break;
    case records:
        opt(L::save, C::browse_save);
        opt(L::load, C::browse_load);
        opt(L::diary, C::history);
        opt(L::travelBook, C::travel_log);
        opt(L::autoSave, C::auto_save);
        break;
    case slots: {
        auto list = layout.get(e.selected);
        for (int dev = 0; dev < 3; dev++) {
            auto label = dev == 0 ? L::zoomKeys : dev == 1 ? L::zoomMouse : L::zoomPad;
            for (int j = 0; j < int(list.size()); j++)
                if (device(list[j].key) == dev)
                    v.push_back({label, slot, j});
            v.push_back({label, slot, -1 - dev});
        }
        if (e.selected >= up && e.selected <= cancel)
            v.push_back({L::inheritKey, follow});
        v.push_back({L::clearKey, clear});
        break;
    }
    case conflict:
        if (e.index >= 0)
            v.push_back({L::swapKey, swap});
        v.push_back({L::replaceKey, replace});
        break;
    case rescue:
        v.push_back({L::rescueKey, resetAll});
        break;
    case confirm:
        v.push_back({L::acceptKey, approve});
        break;
    case importPage:
        for (int i = 0; i < int(imports.size()); i++)
            v.push_back({L::ascii, loadOld, i, imports[i].first});
        break;
    }
    v.push_back({L::back, back});
    return v;
}
static std::string padName(int code, bool ps) {
    if (code >= 64) {
        const int a = zoom::axisIndex(code);
        if (a >= 4)
            return a == 4 ? (ps ? "L2" : "LT") : (ps ? "R2" : "RT");
        return a < 2 ? "L" : "R";
    }
    static constexpr const char *xbox[]{"A", "B", "X", "Y", "View", "Guide", "Menu", "LS", "RS", "LB", "RB"};
    static constexpr const char *sony[]{"X", "O", "[]", "/\\", "Share", "PS", "Options", "L3", "R3", "L1", "R1"};
    if (code > 0 && code <= int(std::size(xbox)))
        return (ps ? sony : xbox)[code - 1];
    if (code <= zoom::button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT))
        return "";
    const char *s = SDL_GameControllerGetStringForButton(SDL_GameControllerButton(code - 1));
    return s ? s : "?";
}

static void draw(int w, int h, const quickmenu::Values &v, quickmenu::Picture &out) {
    auto &e = editor;
    e.hits.clear();
    auto &font = books::commands;
    if (!font.loaded)
        font.read();
    books::Grid grid(w, h, v.widescreen && v.wide_ui, v.retro);
    float scale = grid.scale;
    auto px = [&](int x) { return int(std::round(x * scale)); };
    out.width = px(1200);
    out.height = px(684);
    out.x = (w - out.width) / 2;
    out.y = (h - out.height) / 2;
    out.rgba.assign(size_t(out.width) * out.height, 0);
    auto ink = font.window(out, !v.at_title);
    if (!v.at_title)
        ink.backing = std::max(ink.backing, 180u);
    auto fill = [&](int x, int y, int a, int b, unsigned color) {
        for (int j = std::max(0, px(y)); j < std::min(out.height, px(y + b)); ++j)
            std::fill_n(out.rgba.data() + j * out.width + px(x), px(x + a) - px(x), color);
    };
    auto label = [&](L::Id id, int x, int y, int room, int size, std::string text = {}, bool row = false) {
        const bool ascii = id == L::ascii;
        if (!ascii)
            text = L::english(id);
        if (font.line[id].empty() || (ascii && font.line[id].size() != 95)) {
            int k = std::max(1, std::min(px(size) / 10, px(room) / std::max(1, 6 * int(text.size()))));
            quickmenu::Menu::plain(out, px(x) - int(text.size()) * 3 * k, px(y) - 4 * k, k, text);
            return;
        }
        float len = font.measure(id, text);
        int unit = typography::WindowLayout::fit(len, px(room), typography::FontSize::pixels(px(size), px(40)));
        font.text(ink, id,
                  out.x + px(x) - int(len * unit) / 2 +
                      (row ? (font.rtl ? 1 : -1) * (px(room) - int(len * unit)) / 2 : 0),
                  out.y + px(y), unit, 255, text);
    };
    constexpr unsigned white = 0xffeaeaea, gold = 0xffeeeeee, dim = 0xff565045;
    auto badge = [&](int x, int y, int half, bool round, unsigned edge) {
        int r = round ? 18 : 6;
        for (int j = -19; j <= 19; ++j) {
            int dy = std::max(0, std::abs(j) - 19 + r);
            int a = half - r + int(std::sqrt(r * r - dy * dy));
            fill(x - a, y + j, 2 * a, 1, edge);
            if (std::abs(j) < 17)
                fill(x - a + 2, y + j, 2 * a - 4, 1, 0xb0000000);
        }
    };
    auto arrow = [&](int x, int y, int dx, int dy) {
        for (int k = -11; k <= 10; k++) {
            int r = k < 1 ? 2 : 11 - k;
            if (dx)
                fill(x + k * dx, y - r, 1, 2 * r, gold);
            else
                fill(x - r, y + k * dy, 2 * r, 1, gold);
        }
    };
    const bool ps = confirm::ps || prompts::current == prompts::Device::playstation;
    auto icon = [&](int x, int y, int code) {
        bool stick = code >= 64 && zoom::axisIndex(code) < 4;
        bool dpad = code >= zoom::button(SDL_CONTROLLER_BUTTON_DPAD_UP) &&
                    code <= zoom::button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        std::string text = padName(code, ps);
        bool round = code <= 4 || stick || dpad || code == zoom::button(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
        badge(x, y, round ? 20 : 44, round, white);
        if (dpad) {
            int d = code - zoom::button(SDL_CONTROLLER_BUTTON_DPAD_UP);
            arrow(x, y, d == 2 ? -1 : d == 3, d == 0 ? -1 : d == 1);
        } else if (ps && code == zoom::selectButton) {
            for (int j = -4; j <= 4; ++j)
                fill(x - 4, y + j + 6, 9, 1, white);
            for (int j = 0; j < 7; ++j) {
                fill(x - 1, y - 12 + j, 3, 1, white);
                fill(x - 13 + j, y - 10 + j, 3, 1, white);
                fill(x + 11 - j, y - 10 + j, 3, 1, white);
            }
        } else if (ps && code <= 4) {
            constexpr L::Id glyphs[]{L::padCross, L::padCircle, L::none, L::padTriangle};
            if (code == 3) {
                fill(x - 9, y - 9, 18, 18, white);
                fill(x - 6, y - 6, 12, 12, 0xb0000000);
            } else if (font.line[glyphs[code - 1]].empty())
                label(L::ascii, x, y, 32, 24, text);
            else
                label(glyphs[code - 1], x, y, 34, 29);
        } else if (!ps && code == zoom::selectButton) {
            for (int d : {-5, 5}) {
                fill(x - 11 + d, y - 8 + d, 22, 16, white);
                fill(x - 8 + d, y - 5 + d, 16, 10, 0xb0000000);
            }
        } else {
            label(L::ascii, x, y, round ? 32 : 76, 25, text);
            if (stick) {
                int sign = code & 1 ? 1 : -1;
                bool vertical = zoom::axisIndex(code) % 2;
                arrow(x + 39, y, vertical ? 0 : sign, vertical ? sign : 0);
            }
        }
    };

    auto glyph = [&](int x, int y, int k) {
        if (k >= base) {
            icon(x, y, k - base);
            return;
        }
        if (k == keymap::kWheelUp || k == keymap::kWheelDown) {
            badge(x - 12, y, 16, false, white);
            fill(x - 14, y - 13, 4, 11, white);
            arrow(x + 21, y, 0, k == keymap::kWheelUp ? -1 : 1);
            return;
        }
        if (k == keymap::kMouseLeft || k == keymap::kMouseRight || k == keymap::kMouseMiddle) {
            badge(x, y, 17, false, white);
            fill(x - 15, y, 30, 2, white);
            fill(x - 1, y - 16, 2, 16, white);
            fill(x + 9 * (k - keymap::kMouseMiddle) - 4, y - 13, 8, 11, white);
            return;
        }
        auto s = keymap::input_name(k);
        if (s.starts_with("Keypad "))
            s = "KP " + s.substr(7);
        int half = std::clamp(12 + int(s.size()) * 7, 22, 62);
        badge(x, y, half, false, white);
        label(L::ascii, x, y, half * 2 - 6, 25, s);
    };
    auto show = [&](Bind b, int x, int y) {
        if (b.mod) {
            glyph(x - 77, y, b.mod);
            label(L::ascii, x, y, 20, 24, "+");
        }
        glyph(x + (b.mod ? 72 : 0), y, b.key);
    };
    auto title = [&](Page p) -> Item {
        switch (p) {
        case root:
            return {L::settingsMenu, child};
        case slots:
            return actionItem(e.selected);
        case conflict:
            return actionItem(e.other);
        case confirm:
            return e.question;
        case rescue:
            return {L::rescueKey, child};
        case importPage:
            return {L::oldKeys, child};
        default:
            break;
        }
        for (auto f : e.stack) {
            auto a = items(f.page, v.at_title);
            if (f.row < int(a.size()) && a[f.row].kind == child && a[f.row].id == p)
                return a[f.row];
        }
        return {L::settingsMenu, child};
    };
    auto hint = e.notice;
    int depth = int(e.stack.size());
    for (int i = std::max(0, depth - 3); i < depth; i++) {
        auto &f = e.stack[i];
        auto list = items(f.page, v.at_title);
        f.row = std::clamp(f.row, 0, int(list.size()) - 1);
        bool active = i == depth - 1;
        int n = std::min(10, int(list.size())), first = std::clamp(f.row - 5, 0, int(list.size()) - n);
        int x = depth == 1 ? 380 : active ? 505 : i == depth - 2 ? 86 : 28;
        int y = 12 + (i - depth + std::min(depth, 3)) * 24;
        int size = active && depth > 1 ? 656 : 440;
        int step = 48;
        if (!active && i < depth - 2) {
            ink.frame(out.x + px(x), out.y + px(y), px(size), px(64), scale, true);
            auto parent = title(f.page);
            label(parent.label, x + size / 2, y + 21, size - 80, 24, parent.ascii);
            continue;
        }
        if (!active && depth > 2)
            y += 15;
        ink.frame(out.x + px(x), out.y + px(y), px(size), px(64 + n * step), scale, !active);
        auto head = title(f.page);
        label(head.label, x + size / 2, y + 30, size - 80, 31, head.ascii);
        if (first)
            label(L::ascii, x + size - 38, y + 30, 35, 24, "^");
        if (first + n < int(list.size()))
            label(L::ascii, x + size - 39, y + 47 + n * step, 32, 18, "v");
        for (int r = first; r < first + n; r++) {
            auto &a = list[r];
            int cy = y + 76 + (r - first) * step;
            e.hits.push_back({out.x + px(x), out.y + px(cy - 23), px(size), px(46), i, r});
            if (r == f.row) {
                if (v.at_title && active)
                    ink.pointer(out.x + px(x + 46), out.y + px(cy), scale, true, v.ticks);
                else
                    for (int j = 0; j < 14; j++)
                        fill(x + 22 + j, cy - 11 + j * 3 / 4, 1, 23 - j * 3 / 2, active ? white : dim);
            }
            int room = active && depth > 1 ? 308 : 334;
            label(a.label, x + 53 + room / 2, cy, room, 31, a.ascii, true);
            if (!active || depth == 1)
                continue;
            int cx = x + size - 155;
            if (a.kind == action || a.kind == slot) {
                auto bs = layout.get(a.kind == action ? a.id : e.selected);
                int j = a.kind == slot ? a.id : 0;
                if (a.kind == action && prompts::current != prompts::Device::keyboard)
                    for (int k = 0; k < int(bs.size()); k++)
                        if (device(bs[k].key) == 2) {
                            j = k;
                            break;
                        }
                if (e.listening && r == f.row) {
                    if (e.first)
                        glyph(cx, cy, e.first);
                    else
                        label(L::ascii, cx, cy, 120, 27, "...");
                } else if (j < 0)
                    label(L::ascii, cx, cy, 130, 32, "+");
                else if (j < int(bs.size()))
                    show(bs[j], cx, cy);
                else
                    label(L::unbound, cx, cy, 250, 24);
            } else if (a.kind == setting) {
                auto c = C(a.id);
                if (c == C::sound && !v.at_title)
                    continue;
                auto val = options::value(c, v);
                if (val.id != L::none) {
                    label(val.id, cx, cy, 215, 29, val.ascii);
                    if (r == f.row && c != C::confirm_button) {
                        label(L::ascii, cx - 124, cy, 28, 26, "<");
                        label(L::ascii, cx + 124, cy, 28, 26, ">");
                    }
                }
                if (r == f.row && hint == L::none)
                    hint = options::hint(c, v);
            } else if (a.kind == enable || a.kind == invert)
                label((a.kind == enable ? layout.live : layout.invert) ? L::on : L::off, cx, cy, 230, 28);
            else if (a.kind == rate)
                label(L::ascii, cx, cy, 230, 28, std::to_string(zoom::speeds[layout.speed]) + "%");
        }
    }
    if (hint == L::none && e.current().page == confirm && e.question.kind == resetAll)
        hint = L::confirmReset;
    if (hint == L::none && e.current().page == confirm && e.question.kind == setting)
        hint = L::again;
    if (hint == L::none)
        hint = e.current().page == slots ? L::zoomHelp : e.current().page == conflict ? L::conflictKey : L::choose;
    ink.frame(out.x + px(118), out.y + px(612), px(964), px(68), scale);
    label(hint, 600, 646, 900, 28);
}
} // namespace mapping
