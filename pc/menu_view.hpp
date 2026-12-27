#pragma once
// The host supplies a drawing surface. Select and lay out one active panel.
void compose_panel(int w, int h, unsigned page, bool book) {
    books::commands.sword.height = 0;
    auto grid = [&] {
        return books::Grid(w, h, ps2::widescreen_wanted() && ps2::gs::dq5_ui_wide(),
                           g_retro && ps2::video_scale() == 1);
    };
    books::commands.hyllian = g_gpu_present && g_dq5_crt && !g_crt_custom && g_crt_preset == 0;
    if (page == books::repair || confirm::alert) {
        books::commands.draw(w, h, g_menu_picture, ps2::widescreen_wanted() && ps2::gs::dq5_ui_wide(),
                             SDL_GetTicks(), g_retro && ps2::video_scale() == 1);
    } else if (companions::dialog.active) {
        companions::dialog.draw(grid(), g_menu_picture);
    } else if (confirm::picker.open) {
        books::commands.chooseButton(grid(), g_menu_picture);
    } else if (journey::browser.active() ||
               (!g_menu.is_open() && (!book || journalNote == books::labels::slotError ||
                                      journalNote == books::labels::cardCheck || journalNote == books::labels::needDS) &&
                !g_note_text.empty() && journalNote != books::labels::none)) {
        journey::browser.draw(grid(), g_menu_picture, SDL_GetTicks(),
                              journey::browser.active() ? books::labels::none : journalNote);
    } else if (g_menu.is_open()) {
        g_scale_now = g_scale_next = static_cast<int>(ps2::video_scale());
        quickmenu::Values v;
        v.at_title = page == books::home;
        v.retro = g_retro && ps2::video_scale() == 1;
        for (unsigned i = 0; i < 4; i++)
            v.audio[i] = books::audio[i];
        g_language.describe(v);
        v.ticks = SDL_GetTicks();
        for (unsigned i = 0; i < std::size(v.boosts); ++i)
            v.boosts[i] = dq5_boost(i, 0);
        v.look = keymap::look_name(g_look);
        v.scale_now = g_scale_now;
        v.scale_next = g_scale_next;
        v.scale_locked = false;
        v.sharp_now = g_sharp_now;
        v.sharp_next = g_sharp_next;
        v.sharp_locked = g_sharp_locked;
        if (g_gpu_present && crt_available())
            v.crt = !g_dq5_crt ? "Off" : g_crt_custom ? "Custom" : kCrt[g_crt_preset];
        v.overscan = g_overscan;
        v.wide_ui = ps2::gs::dq5_ui_wide();
        v.widescreen = ps2::widescreen_wanted();
        v.widescreen_built = ps2::g_options.widescreen_built;
        v.fullscreen = SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN;
        if (g_menu.on_keys_page()) {
            for (int a = 0; a < keymap::kChangeableCount; ++a)
                v.key_rows.push_back({keymap::action_label(a), keymap::keys_text(g_keys, a)});
            v.key_note = g_key_note;
        }
        g_menu.draw(w, h, v, g_menu_picture);
    } else if (book) {
        books::commands.draw(w, h, g_menu_picture, ps2::widescreen_wanted() && ps2::gs::dq5_ui_wide(),
                             SDL_GetTicks(), g_retro && ps2::video_scale() == 1);
    } else {
        quickmenu::Menu::draw_note(w, h, g_note_text, g_menu_picture);
    }
}
