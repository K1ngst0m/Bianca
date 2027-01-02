#pragma once

// The preference belongs to the player's library, not a language, memory
// card or keyboard profile. Keep custom source profiles self-contained.
std::string confirm_path;

void load_confirm() {
    const auto issue = ps2::os::env("BIANCA_SAVE_WARNING");
    if (!issue.empty())
        confirm::alert = issue == "card" ? confirm::changedCard :
                         issue == "storage" ? confirm::storage :
                         issue == "conflict" ? confirm::conflict : confirm::unreadable;
    // Source profiles can also have a damaged record, without an upgrade.
    const auto dir = ps2::os::path(ps2::quick_folder("states"));
    const auto newest = ps2::quick_newest_state();
    if (!newest.empty() && !journey::readable(ps2::os::path(newest), false)) confirm::alert = confirm::unreadable;
    for (int i = 0; i < journey::slots; ++i) {
        const auto file = journey::path(dir, i);
        if (journey::occupied(file) && !journey::readable(file, true)) confirm::alert = confirm::unreadable;
    }
    if (confirm::alert)
        std::fprintf(stderr, "[state] Quick save warning %d. Awaiting acknowledgement.\n", int(confirm::alert));
    auto base = ps2::os::env("DQ5_LANGUAGE_FILE");
    if (base.empty())
        base = g_keys_path;
    confirm_path = ps2::os::utf8(ps2::os::path(base).parent_path() / "confirm-button");
    std::ifstream in(ps2::os::path(confirm_path));
    std::string button;
    if (std::getline(in, button) && (button == "bottom" || button == "right")) {
        prompts::south = button == "bottom";
        confirm::picker.asked = true;
        std::fprintf(stderr, "[controls] loaded confirm: %s\n", button.c_str());
    }
}

void begin_confirm() {
    auto pad = g_pads[0];
    if (!pad || confirm::picker.open)
        return;
    const unsigned held = (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A) << confirm::bottom) |
                          (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B) << confirm::right);
    confirm::picker.begin(held);
    if (books::view().page == books::home) {
        books::editing = true;
        books::pointer = 0;
    }
    std::fprintf(stderr, "[controls] choose confirm at frame %llu\n", (unsigned long long)ps2::frames_run());
    menu_paint();
}

void close_confirm() {
    confirm::picker.close();
    books::editing = g_menu.is_open() && books::view().page == books::home;
    for (auto &input : g_resume)
        input.suspend();
    menu_paint();
}

bool confirm_event(const SDL_Event &e) {
    bool button = e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_CONTROLLERBUTTONUP;
    bool primary = button && g_pads[0] && SDL_GameControllerFromInstanceID(e.cbutton.which) == g_pads[0];
    bool shortcut =
        primary && e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_Y;
    auto &picker = confirm::picker;
    if (!picker.open) {
        if (!shortcut || g_menu.is_open() || books::view().page != books::home)
            return false;
        begin_confirm();
        return true;
    }
    if (shortcut || (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) ||
        (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_RIGHT)) {
        close_confirm();
        return true;
    }
    if (primary) {
        const auto key = e.cbutton.button == SDL_CONTROLLER_BUTTON_A   ? confirm::bottom
                         : e.cbutton.button == SDL_CONTROLLER_BUTTON_B ? confirm::right
                                                                       : confirm::none;
        bool down = e.type == SDL_CONTROLLERBUTTONDOWN;
        if (picker.press(key, down)) {
            std::string value = key == confirm::bottom ? "bottom\n" : "right\n";
            std::string why;
            if (ps2::os::replace_file(confirm_path, value.data(), value.size(), &why)) {
                prompts::south = key == confirm::bottom;
                mapping::confirmChoice(prompts::south);
                std::fprintf(stderr, "[controls] saved confirm: %s", value.c_str());
                close_confirm();
                return true;
            }
            picker.failed = true;
            std::fprintf(stderr, "[controls] %s\n", why.c_str());
        }
        if (down && key != confirm::none)
            menu_paint();
    }
    // Still process disconnect, focus, resize and quit events.
    return button || e.type == SDL_CONTROLLERAXISMOTION || e.type == SDL_KEYDOWN || e.type == SDL_KEYUP ||
           (e.type >= SDL_MOUSEMOTION && e.type <= SDL_MOUSEWHEEL);
}
