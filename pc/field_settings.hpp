#pragma once

void field_options() {
    using namespace field;
    static bool was_open = false;
    bool open = active.load();
    if (!open && !was_open)
        return;
    const bool opening = open && !was_open;
    if (opening) {
        reload_keys_if_changed();
        g_language.open();
    }
    was_open = open;
    C choice;
    int step;
    {
        std::lock_guard guard(lock);
        choice = command;
        step = argument;
        command = C::none;
    }
    if (choice == C::key_edit && open && step >= 0 && step < keymap::kChangeableCount)
        g_menu.start_capture(step);
    else if (choice != C::none)
        menu_command(choice, step);
    if (!open) {
        g_menu.stop_capture();
        return;
    }
    Values v;
    v.text = controls::text;
    v.english = controls::english;
    v.look = g_look;
    v.scale = int(ps2::video_scale());
    v.sharp = g_sharp_next;
    v.locked = g_sharp_locked;
    v.crop = g_overscan;
    v.wide = ps2::widescreen_wanted();
    v.layout = ps2::gs::dq5_ui_wide();
    v.full = SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN;
    if (g_gpu_present && crt_available())
        v.crt = !g_dq5_crt ? 0 : g_crt_custom ? 6 : int(g_crt_preset) + 1;
    for (unsigned i = 0; i < std::size(v.boosts); ++i)
        v.boosts[i] = dq5_boost(i, 0);
    if (!g_language.items.empty()) {
        auto &row = g_language.items[g_language.selected];
        v.language = row.id == "ko" ? 6 : row.id == "it" ? 5 : row.id == "es" ? 4 : row.id == "ar" ? 3 : row.id == "en" ? 2 : row.id == "zh" ? 1 : 0;
        quickmenu::Values info;
        g_language.describe(info);
        using State = quickmenu::Values::LanguageState;
        switch (info.language_state) {
        case State::locked:
            v.status = Values::fixed;
            break;
        case State::pending:
            v.status = Values::next;
            break;
        case State::saved:
            v.status = Values::saved;
            break;
        case State::current:
            v.status = Values::installed;
            break;
        case State::importable:
            v.status = Values::missing;
            break;
        case State::importing:
            v.status = Values::importing;
            break;
        case State::failed:
            v.status = Values::failed;
            break;
        default:
            break;
        }
    }
    v.confirm_button = confirm::symbol();
    v.capture = g_menu.capturing();
    static std::vector<Values::Binding> bindings;
    if (opening || choice == C::key_defaults || values.capture != v.capture) {
        bindings.clear();
        for (int i = 0; i < keymap::kChangeableCount; ++i)
            bindings.push_back({keymap::action_label(i), keymap::keys_text(g_keys, i)});
    }
    v.bindings = bindings;
    std::lock_guard guard(lock);
    values = std::move(v);
}

// Redraw just the moving cursor. The running title presents the result on
// its next frame. An extra present here would block that frame on VSync.
bool animate_settings(Uint32 now) {
    auto &commands = books::commands;
    auto &sword = commands.sword;
    if (!sword.height || sword.renderScale != int(ps2::video_scale()))
        return false;
    auto &p = g_menu_picture;
    int first = sword.top, end = first + sword.height;
    sword.paint(commands.window(p, false), commands.cursor, now);
    first = std::min(first, sword.top);
    end = std::max(end, sword.top + sword.height);
    const auto *rows = p.rgba.data() + first * p.width;
#ifdef PS2_GPU
    if (g_gpu_present)
        return ps2::gs::gpu::overlay_rows(rows, p.width, first, end - first);
#endif
    if (!g_menu_texture) return false;
    SDL_Rect rect{0, first, p.width, end - first};
    return SDL_UpdateTexture(g_menu_texture, &rect, rows, p.width * 4) == 0;
}

void title_update() {
    static std::uint64_t shown = 0;
    auto wanted = books::display.load();
    static Uint32 next_pulse = SDL_GetTicks(), phase = 0;
    const auto now = SDL_GetTicks();
    // Preserve the refresh phase across polls that arrive a millisecond
    // early or late. A settings page must also animate while paused.
    const auto next = [&]() {
        if (!SDL_TICKS_PASSED(now, next_pulse))
            return;
        if (now - next_pulse > 32)
            next_pulse = now;
        do {
            phase += 1001;
            next_pulse += phase / 60;
            phase %= 60;
        } while (SDL_TICKS_PASSED(now, next_pulse));
    };
    const auto book = books::View::from(wanted);
    // A fresh boot may not yet have presented a single picture. Pausing
    // there would leave the recovery prompt behind an unmapped window.
    if (confirm::alert && !g_menu.is_open() && book.page != books::repair &&
        (SDL_GetWindowFlags(g_window) & SDL_WINDOW_INPUT_FOCUS) &&
        (!books::opening || ps2::frames_run() >= 120))
        open_menu("Quick save warning");
    if (book.page == books::repair && !g_menu.is_open())
        open_menu("DS content missing");
    if (!confirm::picker.asked && confirm::connected && book.page == books::home && !g_menu.is_open())
        begin_confirm();
    if (confirm::picker.open &&
        (!confirm::connected || (book.page != books::home && !field::active && !g_menu.is_open())))
        close_confirm();
    const bool cursor = !confirm::picker.open && (book.page == books::home || book.row || book.choice);
    if (shown != wanted || (cursor && !g_menu.is_open() && SDL_TICKS_PASSED(now, next_pulse))) {
        next();
        bool desktop = (wanted & 255) == books::home;
        if ((shown & 255) != (wanted & 255) && ((shown & 255) == books::home || desktop))
            SDL_ShowCursor((desktop || g_menu.is_open()) ? SDL_ENABLE : SDL_DISABLE);
        if ((shown & 255) != (wanted & 255))
            apply_mouse_mode();
        const auto previous = shown;
        shown = wanted;
        menu_paint(book.page == books::load && book.page != (previous & 255));
    }
    if (!confirm::picker.open && g_menu.is_open() && SDL_TICKS_PASSED(now, next_pulse)) {
        next();
        const bool live = book.page == books::home;
        if (!live || !animate_settings(now))
            menu_paint(!live);
    }
    auto request = books::request.exchange(0);
    if (request == books::openSession && !g_menu.is_open()) {
        // Use the normal slot loader, including its card and DS guards.
        journey::browser.row = journey::lastSession;
        journey::confirmedCard = -1;
        journey::requested = journey::lastSession;
        g_note_wanted = true;
        ps2::quick_request(ps2::QuickKey::load);
    }
    if (request == books::settings && !g_menu.is_open())
        open_menu("Game settings");
    if (request == books::leave && !g_menu.is_open()) {
        ps2::flush_memory_card();
        ps2::halt("quit from the main menu");
    }
}
