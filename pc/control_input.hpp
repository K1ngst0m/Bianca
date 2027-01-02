#pragma once
namespace mapping {
static void leave() {
    auto &e = editor;
    if (e.stack.size() > 1) {
        e.stack.pop_back();
        menu_paint();
    } else
        close_menu("Back");
}
static void apply(Layout next) {
    auto &e = editor;
    if (!save(std::move(next)))
        e.notice = L::keyError;
    else
        e.notice = L::none;
    if (e.current().page == slots)
        e.current().row = 0;
    menu_paint();
}
static void change(Bind b, Kind how = slot) {
    auto &e = editor;
    e.listening = false;
    e.first = 0;
    e.notice = L::none;
    auto n = layout;
    int i = e.selected;
    n.edit(i);
    auto &list = n.keys[i];
    if (e.index >= 0 && list[e.index] == b) {
        menu_paint();
        return;
    }
    if (!b.valid() || list.size() >= 128 || std::any_of(list.begin(), list.end(), [&](auto x) { return x.same(b); })) {
        e.notice = L::zoomConflict;
        menu_paint();
        return;
    }
    int j = n.conflict(i, b);
    if (j >= 0 && how == slot) {
        e.pending = b;
        e.other = j;
        e.push(conflict);
        menu_paint();
        return;
    }
    if (how != slot)
        e.stack.pop_back();
    if (j >= 0) {
        n.edit(j);
        auto &old = n.keys[j];
        std::erase_if(old, [&](Bind x) { return x.same(b); });
        if (how == swap && e.index >= 0) {
            if (device(list[e.index].key) != device(b.key) || n.conflict(i, list[e.index]) >= 0) {
                e.notice = L::zoomConflict;
                menu_paint();
                return;
            }
            old.push_back(list[e.index]);
        }
    }
    if (e.index >= 0)
        list[e.index] = b;
    else
        list.push_back(b);
    apply(n);
}
static void navigate(int a) {
    auto &e = editor;
    auto &f = e.current();
    auto list = items(f.page, books::view().page == books::home);
    f.row = std::clamp(f.row, 0, int(list.size()) - 1);
    auto item = list[f.row];
    e.notice = L::none;
    if ((a == close || a == settings) && !e.recovery) {
        close_menu("Settings");
        return;
    }
    if (a == cancel) {
        leave();
        return;
    }
    if (a == up || a == down || a == prev || a == next) {
        int step = a == up ? -1 : a == down ? 1 : a == prev ? -8 : 8;
        f.row = (f.row + step % int(list.size()) + int(list.size())) % int(list.size());
        menu_paint();
        return;
    }
    int step = a == left ? -1 : 1;
    if (a != accept && item.kind != setting && item.kind != enable && item.kind != invert && item.kind != rate)
        return;
    auto n = layout;
    switch (item.kind) {
    case back:
        return leave();
    case child:
        e.push(Page(item.id));
        break;
    case action:
        e.selected = item.id;
        e.push(slots);
        break;
    case slot:
        e.index = item.id;
        e.first = 0;
        e.listening = true;
        {
            int dev = item.id < 0 ? -1 - item.id : device(layout.get(e.selected)[item.id].key);
            e.notice = dev == 0 ? L::capture : dev == 1 ? L::zoomMouseHint : L::zoomListen;
        }
        break;
    case follow:
        n.custom[e.selected] = false;
        n.keys[e.selected].clear();
        return apply(n);
    case clear:
        n.edit(e.selected);
        n.keys[e.selected].clear();
        return apply(n);
    case enable:
        n.live = !n.live;
        return apply(n);
    case invert:
        n.invert = !n.invert;
        return apply(n);
    case rate:
        n.speed = (n.speed + step + 8) % 8;
        return apply(n);
    case swap:
    case replace:
        return change(e.pending, item.kind);
    case approve: {
        auto q = e.question;
        e.stack.pop_back();
        if (q.kind == setting) {
            menu_command(C(q.id), 1);
            return;
        }
        if (q.kind == resetAll)
            n = factory(keymap::defaults(), prompts::south);
        else
            n = imports[q.id].second;
        if (!save(n)) {
            e.notice = L::keyError;
            break;
        }
        e = {};
        menu_paint();
        return;
    }
    case setting: {
        auto c = C(item.id);
        if (c == C::sound && f.page == root) {
            if (a == accept) {
                close_menu("Sound");
                if (!field::active)
                    field::shortcut = true;
            }
            return;
        }
        if (c != C::title && c != C::quit) {
            if (c == C::history || c == C::browse_save || c == C::browse_load || c == C::travel_log ||
                c == C::confirm_button) {
                if (a != accept)
                    return;
                if (c != C::confirm_button)
                    close_menu("Records");
            }
            menu_command(c == C::language && a == accept ? C::set_language : c, step);
            return;
        }
        if (a != accept)
            return;
        [[fallthrough]];
    }
    case resetAll:
    case loadOld:
        e.question = item;
        e.push(confirm);
        e.current().row = 1;
        break;
    }
    menu_paint();
}
static float raw(int code) {
    if (code >= base)
        return zoom::controller.sample(g_pads[0], code - base);
    if (code >= keymap::kWheelUp)
        return SDL_TICKS_PASSED(SDL_GetTicks(), code == keymap::kWheelUp ? g_wheel_up_until : g_wheel_down_until) ? 0.f
                                                                                                                  : 1.f;
    if (code >= 1000)
        return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(code - 999)) ? 1.f : 0.f;
    return code && SDL_GetKeyboardState(nullptr)[code] ? 1.f : 0.f;
}
static bool overlay() {
    return g_menu.is_open() && !journey::browser.active() && !companions::dialog.active && !confirm::picker.open &&
           !confirm::alert;
}
static bool nativeMenu() {
    return books::view().page != books::game || field::active;
}
static bool allowed(int a) {
    if (a >= up)
        return g_menu.is_open() || nativeMenu();
    if (a == settings || a == fullscreen)
        return true;
    if (g_menu.is_open())
        return false;
    if (a == loadList && books::view().page == books::home)
        return true;
    if (nativeMenu())
        return false;
    if (a >= zoomIn && a <= reset)
        return layout.live;
    if (a == party)
        return companions::chatEnabled;
    if (a == reveal)
        return journey::talking;
    return true;
}
static std::array<bool, base + 80> consumed{};
static bool suppressed(int code) {
    return consumed[code] || (code == btn(7) && allowed(party) && !layout.custom[party] && books::enabled());
}
static bool matches(Bind b, int code) {
    return b.key == code && (!b.mod || raw(b.mod));
}
static int resolve(int code) {
    for (int pass = 1; pass >= 0; --pass)
        for (int i = count - 1; i >= 0; --i) {
            if (!allowed(i))
                continue;
            if (i < help && !pass)
                continue;
            auto test = [&](const List &list) {
                for (auto b : list)
                    if (bool(b.mod) == pass && matches(b, code)) {
                        if (pass) {
                            consumed[b.mod] = true;
                            consumed[code] = true;
                        }
                        return true;
                    }
                return false;
            };
            if (i >= up && !layout.custom[i] ? test(layout.get(i)) : test(layout.keys[i]))
                return i;
        }
    return -1;
}
static bool recording(int code, bool press, bool release) {
    auto &m = editor;
    if (!m.listening)
        return false;
    if (press &&
        ((code == SDL_SCANCODE_ESCAPE && !raw(SDL_SCANCODE_LSHIFT)) || code == btn(SDL_CONTROLLER_BUTTON_GUIDE))) {
        m.first = 0;
        m.listening = false;
        m.notice = L::none;
        menu_paint();
        return true;
    }
    int dev = m.index < 0 ? -1 - m.index : device(layout.get(m.selected)[m.index].key);
    if (!code || device(code) != dev)
        return true;
    if (release && code == m.first)
        change({code});
    else if (press) {
        if (code == SDL_SCANCODE_ESCAPE && m.first == SDL_SCANCODE_LSHIFT)
            change({code});
        else if (m.first && code != m.first)
            change({code, m.first});
        else if ((code >= SDL_SCANCODE_LCTRL && code <= SDL_SCANCODE_RGUI) ||
                 (dev == 2 && (code < base + 64 || code >= ax(4, false))))
            m.first = code;
        else
            change({code});
    }
    return true;
}
static bool rescueHeld = false;
static void update() {
    auto &m = editor;
    const bool focus = SDL_GetWindowFlags(g_window) & SDL_WINDOW_INPUT_FOCUS;
    static Uint32 since = 0;
    bool held = focus && ((raw(select) && raw(start)) || ((SDL_GetModState() & KMOD_CTRL) &&
                                                          (SDL_GetModState() & KMOD_SHIFT) && raw(SDL_SCANCODE_F1)));
    if (!held) {
        since = 0;
        rescueHeld = false;
    } else if (!since)
        since = SDL_GetTicks();
    else if (!rescueHeld && SDL_GetTicks() - since >= 2000) {
        rescueHeld = true;
        confirm::picker.close();
        if (g_menu.is_open())
            close_menu("Recovery");
        open_menu("Recovery");
        m = {};
        m.stack = {{rescue}};
        m.recovery = true;
        menu_paint();
    }
    static bool offered = false;
    if (migrate && !offered && !g_menu.is_open() && !confirm::picker.open &&
        (!books::opening || !books::enabled() || books::view().page == books::home)) {
        offered = true;
        open_menu("Layouts");
        m.stack = {{importPage}};
        m.recovery = true;
        menu_paint();
    }
    for (int i = 1; i < int(consumed.size()); i++)
        if (consumed[i] && !raw(i))
            consumed[i] = false;
    auto level = [&](int a) {
        float x = 0;
        if (focus && allowed(a) && !confirm::picker.open)
            for (auto b : layout.keys[a]) {
                if (b.mod && !raw(b.mod))
                    continue;
                if (!b.mod && modifierSince[b.key] && SDL_GetTicks() - modifierSince[b.key] < 250)
                    continue;
                if (!b.mod && b.key >= base && consumed[b.key] && a == fast && raw(select))
                    continue;
                float v = raw(b.key);
                if (v && b.mod)
                    consumed[b.key] = consumed[b.mod] = true;
                x = std::max(x, v);
            }
        return x;
    };
    static bool live = false;
    bool playing = focus && !g_menu.is_open() && !nativeMenu() && layout.live;
    if (live && !playing) {
        auto idle = journey::LensRequest::none;
        journey::zoomRequest.compare_exchange_strong(idle, journey::LensRequest::stop);
    }
    live = playing;
    float speed = zoom::speeds[layout.speed] * (layout.invert ? -.01f : .01f);
    journey::zoomAxis = (level(zoomOut) - level(zoomIn)) * speed;
    journey::hurry = level(reveal) > 0;
    g_battle_key = level(fast) > 0;
    static bool chatting = false;
    bool now = level(party) > 0;
    if (now && !chatting)
        partyPress.begin(1);
    if (!now && chatting)
        partyPress.poll(1);
    chatting = now;
}
static bool event(const SDL_Event &e) {
    auto &m = editor;
    static bool latched[SDL_CONTROLLER_AXIS_MAX]{};
    if (e.type == SDL_CONTROLLERDEVICEREMOVED ||
        (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST)) {
        std::fill_n(latched, SDL_CONTROLLER_AXIS_MAX, false);
        consumed = {};
        modifierSince = {};
        tapUntil = {};
        if (m.listening)
            m.notice = L::none;
        m.listening = false;
        m.first = 0;
        journey::zoomAxis = 0;
        return false;
    }
    int code = 0;
    bool release = false, repeat = false;
    switch (e.type) {
    case SDL_KEYUP:
    case SDL_KEYDOWN:
        code = e.key.keysym.scancode;
        release = e.type == SDL_KEYUP;
        repeat = e.key.repeat;
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        code = mouse_input(e.button.button);
        release = e.type == SDL_MOUSEBUTTONUP;
        break;
    case SDL_MOUSEWHEEL:
        code = (e.wheel.y > 0) != (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) ? keymap::kWheelUp : keymap::kWheelDown;
        break;
    case SDL_CONTROLLERBUTTONUP:
    case SDL_CONTROLLERBUTTONDOWN:
        if (!g_pads[0] || SDL_GameControllerFromInstanceID(e.cbutton.which) != g_pads[0])
            return true;
        code = btn(e.cbutton.button);
        release = e.type == SDL_CONTROLLERBUTTONUP;
        break;
    case SDL_CONTROLLERAXISMOTION: {
        if (!g_pads[0] || SDL_GameControllerFromInstanceID(e.caxis.which) != g_pads[0])
            return true;
        auto a = e.caxis.axis;
        int v = e.caxis.value;
        if (std::abs(v) < 8000) {
            latched[a] = false;
            release = true;
            code = ax(a, true);
        } else if (std::abs(v) < 20000 || latched[a])
            return true;
        else {
            latched[a] = true;
            code = ax(a, v > 0);
        }
        break;
    }
    default:
        return false;
    }
    if (!code || !(SDL_GetWindowFlags(g_window) & SDL_WINDOW_INPUT_FOCUS))
        return true;
    if (code == SDL_SCANCODE_F1 && (SDL_GetModState() & KMOD_CTRL) && (SDL_GetModState() & KMOD_SHIFT))
        return true;
    if (overlay() && recording(code, !release && !repeat, release))
        return true;
    if (release) {
        if (modifierSince[code] && !consumed[code] && SDL_GetTicks() - modifierSince[code] < 250)
            tapUntil[code] = SDL_GetTicks() + 70;
        modifierSince[code] = 0;
        return true;
    }
    if (!repeat && !g_menu.is_open()) {
        for (int i = 0; i < up; i++)
            if (allowed(i))
                for (auto b : layout.keys[i])
                    if (b.mod == code)
                        modifierSince[code] = SDL_GetTicks();
    }
    if (!g_menu.is_open() && books::view().page == books::home && code == btn(SDL_CONTROLLER_BUTTON_Y) &&
        !layout.custom[keymap::Triangle] && resolve(code) < 0) {
        begin_confirm();
        return true;
    }
    if (code == select && raw(start) && !g_menu.is_open() && !layout.custom[settings]) {
        consumed[select] = consumed[start] = true;
        open_menu("Settings");
        return true;
    }
    int a = resolve(code);
    if (e.type == SDL_MOUSEWHEEL && a != zoomIn && a != zoomOut)
        (code == keymap::kWheelUp ? g_wheel_up_until : g_wheel_down_until) = SDL_GetTicks() + 90;
    if (!g_menu.is_open() && !nativeMenu() && controls::commandOpen)
        for (int nav = up; nav <= cancel; nav++)
            if (layout.custom[nav])
                for (auto b : layout.keys[nav])
                    if (matches(b, code)) {
                        consumed[code] = false;
                        return true;
                    }
    if (m.recovery && overlay()) {
        a = code == SDL_SCANCODE_RETURN || code == btn(0) || code == btn(1) || code == 1000 ? accept
            : code == SDL_SCANCODE_ESCAPE || code == btn(4) || code == 1002                 ? cancel
            : code == SDL_SCANCODE_UP || code == btn(11)                                    ? up
            : code == SDL_SCANCODE_DOWN || code == btn(12)                                  ? down
                                                                                            : -1;
    }
    if (repeat && !(a >= up && a <= right))
        return true;
    if (overlay()) {
        if (code == keymap::kMouseLeft && (a == accept || m.recovery)) {
            int w, h, pw, ph;
            SDL_GetWindowSize(g_window, &w, &h);
            window_pixels(pw, ph);
            int x, y;
            SDL_GetMouseState(&x, &y);
            x = x * pw / std::max(w, 1);
            y = y * ph / std::max(h, 1);
            for (auto it = m.hits.rbegin(); it != m.hits.rend(); ++it)
                if (x >= it->x && x < it->x + it->w && y >= it->y && y < it->y + it->h) {
                    m.stack.resize(it->depth + 1);
                    m.current().row = it->row;
                    navigate(accept);
                    break;
                }
            return true;
        }
        if (a == fullscreen)
            toggle_fullscreen();
        else if (a >= up || a == settings)
            navigate(a);
        else if (code == SDL_SCANCODE_DELETE || code == btn(3)) {
            if (m.current().page == slots) {
                auto item = items(slots, false)[m.current().row];
                if (item.kind == slot && item.id >= 0) {
                    auto n = layout;
                    n.edit(m.selected);
                    auto &v = n.keys[m.selected];
                    v.erase(v.begin() + item.id);
                    apply(n);
                }
            }
        }
        return true;
    }
    if (g_menu.is_open()) {
        if (e.type == SDL_MOUSEBUTTONDOWN && code == 1000 && a == accept)
            return journal_navigation(e);
        if (a >= up || a == settings) {
            SDL_Event event{};
            event.type = SDL_KEYDOWN;
            constexpr SDL_Scancode dest[] = {SDL_SCANCODE_UP,    SDL_SCANCODE_DOWN,   SDL_SCANCODE_LEFT,
                                             SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE,
                                             SDL_SCANCODE_UP,    SDL_SCANCODE_DOWN,   SDL_SCANCODE_ESCAPE};
            event.key.keysym.scancode = a == settings ? SDL_SCANCODE_ESCAPE : dest[a - up];
            return journal_navigation(event);
        }
        return true;
    }
    if (a >= help && a < up) {
        // The native dialogue path reads the inherited R2 binding from port 1.
        if (a != reveal || layout.custom[reveal])
            consumed[code] = true;
        switch (a) {
        case settings:
            open_menu("Settings");
            break;
        case help:
            open_menu("Controls");
            editor.push(controlsPage);
            menu_paint();
            break;
        case zoomIn:
        case zoomOut:
            if (e.type == SDL_MOUSEWHEEL)
                journey::zoomWheelSteps.fetch_add((a == zoomIn ? 1 : -1) * std::abs(e.wheel.y) *
                                                  zoom::speeds[layout.speed] * (layout.invert ? -.01f : .01f));
            break;
        case reset:
            journey::zoomRequest = journey::LensRequest::reset;
            break;
        case travel:
            menu_command(C::travel_log, 1);
            break;
        case history:
            menu_command(C::history, 1);
            break;
        case saveList:
            menu_command(C::browse_save, 1);
            break;
        case loadList:
            menu_command(C::browse_load, 1);
            break;
        case filter:
            cycle_look();
            break;
        case crt:
            menu_command(C::crt, 0);
            break;
        case instantSave:
            ps2::quick_request(ps2::QuickKey::save);
            break;
        case instantLoad:
            ps2::quick_request(ps2::QuickKey::load);
            break;
        case report:
            ps2::quick_request(ps2::QuickKey::report);
            break;
        case fullscreen:
            toggle_fullscreen();
            break;
        }
        return true;
    }

    return !(e.type == SDL_MOUSEBUTTONDOWN && books::view().page == books::home && code == keymap::kMouseLeft);
}
} // namespace mapping
