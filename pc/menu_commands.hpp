#pragma once
// Handle game-specific actions before the host handles window and device commands.
static bool save_on_exit(journey::Exit source) {
    if (!journey::playing || !journey::automatic || !journey::inAdventure ||
        books::view().page != books::game || books::restart)
        return false;
    // A retry from the window manager must release the modal pause.
    if (confirm::alert == confirm::failedExit) confirm::alert = confirm::clear;
    auto expected = journey::Exit::idle;
    journey::closing.compare_exchange_strong(expected, source);
    return true;
}

static bool player_action(quickmenu::Command c, int step) {
    using quickmenu::Command;
    switch (c) {
    case Command::travel_log:
        almanac::requested = true;
        return true;
    case Command::history:
        open_menu("Dialogue log", journey::Panel::history);
        return true;
    case Command::browse_save:
        open_menu("Record", journey::Panel::write);
        return true;
    case Command::browse_load:
        open_menu("Continue", journey::Panel::read);
        return true;
    case Command::auto_save:
        journey::automatic = !journey::automatic;
        preferences::save(preferences::autos, journey::automatic);
        break;
    case Command::reveal:
        journey::rate = step < 0 ? (journey::rate == 1 ? 8 : journey::rate / 2)
                                 : (journey::rate == 8 ? 1 : journey::rate * 2);
        preferences::save(preferences::reveal, journey::rate);
        break;
    case Command::language:
        g_language.change(step);
        break;
    case Command::set_language:
        g_language.change(0);
        break;
    case Command::screen_mode:
        if (journey::custom)
            break;
        journey::mode = (journey::mode + step + 3) % 3;
        g_retro = journey::mode != 0;
        preferences::save(preferences::mode, journey::mode);
        g_scale_now = g_scale_next = g_retro ? 1 : preferences::current[preferences::scale];
        ps2::set_video_scale(g_scale_now);
        apply_video_options();
        std::fprintf(stderr, "[menu] live display %d scale %d\n", journey::mode.load(), g_scale_now);
        break;
    case Command::font_style:
        typography::style = typography::cycle(typography::style, step);
        preferences::save(preferences::fontStyle, typography::style);
        std::fprintf(stderr, "[menu] font-style %s\n", typography::options[typography::style]);
        break;
    case Command::font_size: {
        using Size = typography::FontSize;
        Size::index = Size::next(Size::index, step);
        preferences::save(preferences::fontSize, Size::index);
        std::fprintf(stderr, "[menu] font-size %d\n", Size::percent[Size::index]);
        break;
    }
    case Command::translation:
        if (controls::text == controls::Text::available) {
            controls::english = !controls::english;
            preferences::save(preferences::translation, controls::english);
        }
        break;
    case Command::invert_x:
    case Command::quick_action: {
        auto n=mapping::layout;
        if(c==Command::invert_x)n.flip=!n.flip;
        else n.quick=!n.quick;
        if(!mapping::save(n))mapping::editor.notice=books::labels::keyError;
        break;
    }
    case Command::speaker_box:
        journey::speakerBox = !journey::speakerBox;
        preferences::save(preferences::speakerBox, journey::speakerBox);
        std::fprintf(stderr, "[menu] speaker-box %d\n", int(journey::speakerBox));
        break;
    case Command::portraits:
        journey::portraits = !journey::portraits;
        preferences::save(preferences::portraits, journey::portraits);
        break;
    case Command::item_icons:
        journey::itemIcons = !journey::itemIcons;
        preferences::save(preferences::itemIcons, journey::itemIcons);
        break;
    case Command::battle_portraits:
        journey::battlePortraits = !journey::battlePortraits;
        preferences::save(preferences::battlePortraits, journey::battlePortraits);
        break;
    case Command::camera_zoom:
        journey::setCameraZoom(journey::nextZoom(journey::cameraZoom, step));
        preferences::save(preferences::cameraZoom, journey::cameraZoom);
        break;
    case Command::portrait_frame:
        journey::portraitFrame = !journey::portraitFrame;
        preferences::save(preferences::portraitFrame, journey::portraitFrame);
        break;
    case Command::textures:
        if (!journey::texturePack)
            break;
        journey::textures = !journey::textures;
        preferences::save(preferences::textures, journey::textures);
        std::fprintf(stderr, "[menu] textures %d\n", int(journey::textures));
        break;
    case Command::fps:
        journey::motion = (journey::motion + step + journey::rateCount) % journey::rateCount;
        preferences::save(preferences::fps, journey::motion);
        std::fprintf(stderr, "[menu] live motion %s\n", journey::rateName(journey::motion).c_str());
        break;
    case Command::exp:
    case Command::gold:
    case Command::speed:
    case Command::encounters:
    case Command::drops:
    case Command::recruits:
        preferences::save(preferences::Key(preferences::exp + int(c) - int(Command::exp)),
                          dq5_boost(unsigned(c) - unsigned(Command::exp), step));
        break;
    case Command::crt: {
        if (!g_gpu_present || !crt_available())
            break;
        const int count = ps2::os::env("DQ5_CRT_DIR").empty() ? 2 : int(std::size(kCrt)) + 1;
        const int selected = int(g_crt_preset) + 1;
        const int choice =
            step ? ((g_dq5_crt ? selected : 0) + step + count) % count : (g_dq5_crt ? 0 : selected);
        g_dq5_crt = choice != 0;
        if (choice)
            g_crt_preset = choice - 1;
        preferences::save(preferences::crt, preferences::crtValue());
        apply_video_options();
        std::fprintf(stderr, "[menu] CRT %s\n",
                     !choice        ? "off"
                     : g_crt_custom ? "custom"
                                    : kCrt[g_crt_preset]);
        break;
    }
    case Command::ui_layout: {
        const bool wide = !ps2::gs::dq5_ui_wide();
        ps2::gs::dq5_set_ui_wide(wide);
        preferences::save(preferences::layout, wide);
        g_keys.wide_ui = wide;
        std::fprintf(stderr, "[menu] UI layout %s\n", wide ? "wide" : "compat");
        rewrite_keys_file([wide](const std::string &t) { return keymap::with_layout(t, wide); }, "UI layout");
        break;
    }
    case Command::confirm_button:
        begin_confirm();
        return true;
    case Command::sound:
    case Command::music:
    case Command::effects:
    case Command::text_speed:
        books::configure(unsigned(c) - unsigned(Command::sound), step);
        break;
    default:
        return false;
    }
    menu_paint();
    return true;
}
