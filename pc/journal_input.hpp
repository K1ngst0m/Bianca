#pragma once

// Keep the tap pending only while the same input owns the press. SDL ticks
// are wall time, so speed boosts do not change the long press threshold.
struct PartyPress {
    unsigned source{}, start{};
    void begin(unsigned device) {
        if (!source) { source = device; start = SDL_GetTicks(); }
    }
    void poll(unsigned release = 0) {
        if (!source) return;
        if (g_menu.is_open() || confirm::picker.open || !companions::chatEnabled ||
            books::view().page != books::game || !(SDL_GetWindowFlags(g_window) & SDL_WINDOW_INPUT_FOCUS) ||
            (source == 2 && !g_pads[0])) { source = 0; return; }
        if (SDL_GetTicks() - start >= 350) companions::choosing = true;
        else if (source == release) companions::request = true;
        else return;
        source = 0;
    }
} partyPress;

bool journal_shortcut(const SDL_Event &e) {
    using quickmenu::Command;
    if (e.type == SDL_KEYUP && e.key.keysym.scancode == SDL_SCANCODE_T && partyPress.source == 1) {
        partyPress.poll(1);
        return true;
    }
    if (e.type == SDL_CONTROLLERBUTTONUP && e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK &&
        partyPress.source == 2 && SDL_GameControllerFromInstanceID(e.cbutton.which) == g_pads[0]) {
        partyPress.poll(2);
        return true;
    }
    if (!g_menu.capturing() && books::enabled() && !confirm::picker.open) {
        const auto bound = [](int key) {
            for (const auto &list : g_keys.inputs)
                if (std::find(list.begin(), list.end(), key) != list.end())
                    return true;
            return false;
        };
        if (e.type == SDL_KEYDOWN && !e.key.repeat && !bound(e.key.keysym.scancode)) {
            switch (e.key.keysym.scancode) {
            case SDL_SCANCODE_G:
                if (books::view().page == books::game && !books::opening) {
                    menu_command(Command::travel_log, 1);
                    return true;
                }
                break;
            case SDL_SCANCODE_T:
                if (companions::chatEnabled && books::view().page == books::game) {
                    partyPress.begin(1);
                    return true;
                }
                break;
            case SDL_SCANCODE_F6:
                menu_command(Command::browse_save, 1);
                return true;
            case SDL_SCANCODE_F7:
                menu_command(Command::browse_load, 1);
                return true;
            case SDL_SCANCODE_F10:
                menu_command(Command::history, 1);
                return true;
            default:
                break;
            }
        }
        if (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK &&
            g_pads[0] && SDL_GameControllerFromInstanceID(e.cbutton.which) == g_pads[0] &&
            companions::chatEnabled && books::view().page == books::game) {
            partyPress.begin(2);
            return true;
        }
        if (e.type == SDL_CONTROLLERBUTTONDOWN && g_pads[0] &&
            SDL_GameControllerFromInstanceID(e.cbutton.which) == g_pads[0] &&
            SDL_GameControllerGetButton(g_pads[0], SDL_CONTROLLER_BUTTON_BACK)) {
            switch (e.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_Y:
                menu_command(Command::history, 1);
                return true;
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
                menu_command(Command::browse_save, 1);
                return true;
            case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
                menu_command(Command::browse_load, 1);
                return true;
            default:
                break;
            }
        }
    }
    return false;
}

bool journal_navigation(const SDL_Event &e) {
    using quickmenu::Command;
    if (companions::dialog.active) {
        auto &panel = companions::dialog;
        bool cancel = false, accept = false;
        if (panel.picking()) {
            int d = 0;
            if (e.type == SDL_KEYDOWN) {
                auto k = e.key.keysym.scancode;
                d = k == SDL_SCANCODE_UP || k == SDL_SCANCODE_W ? -1 :
                    k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_S ? 1 : 0;
            } else if (e.type == SDL_CONTROLLERBUTTONDOWN)
                d = e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP ? -1 :
                    e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN ? 1 : 0;
            else if (e.type == SDL_MOUSEWHEEL) d = e.wheel.y > 0 ? -1 : 1;
            else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                int w,h;
                SDL_GetWindowSize(g_window, &w, &h);
                int px = e.button.x * (panel.left + panel.right) / std::max(1,w);
                int py = (e.button.y - h / 2) * (panel.left + panel.right) / std::max(1,w);
                int dy = py + (int(panel.choices.rows.size()) - 1) * panel.step/2;
                if (px < panel.left || px >= panel.right || dy < 0 || !panel.step ||
                    dy / panel.step >= int(panel.choices.rows.size())) return true;
                panel.focus = dy / panel.step;
            }
            if (d) { panel.move(d); menu_paint(); return true; }
        }
        if (e.type == SDL_KEYDOWN && !e.key.repeat) {
            auto key = e.key.keysym.scancode;
            cancel = key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_BACKSPACE;
            accept = key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_SPACE || key == SDL_SCANCODE_E ||
                     key == SDL_SCANCODE_T;
        } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
            auto k = e.cbutton.button;
            if (k == SDL_CONTROLLER_BUTTON_A || k == SDL_CONTROLLER_BUTTON_B) {
                accept = (k == SDL_CONTROLLER_BUTTON_A) == bool(prompts::south);
                cancel = !accept;
            }
        } else if (e.type == SDL_MOUSEBUTTONDOWN) {
            cancel = e.button.button == SDL_BUTTON_RIGHT;
            accept = e.button.button == SDL_BUTTON_LEFT;
        } else
            return e.type == SDL_KEYUP || e.type == SDL_KEYDOWN || e.type == SDL_CONTROLLERBUTTONUP;
        if (cancel || (accept && (panel.picking() ? panel.choose() : panel.advance())))
            close_menu("Party");
        else
            menu_paint();
        return true;
    }
    if (journey::browser.active()) {
        auto &b = journey::browser;
        int step = 0;
        bool ok = false, back = false;
        if (e.type == SDL_KEYDOWN) {
            switch (e.key.keysym.scancode) {
            case SDL_SCANCODE_UP:
            case SDL_SCANCODE_W:
                step = -1;
                break;
            case SDL_SCANCODE_DOWN:
            case SDL_SCANCODE_S:
                step = 1;
                break;
            case SDL_SCANCODE_LEFT:
            case SDL_SCANCODE_A:
                step = b.history() ? 1 : -1;
                break;
            case SDL_SCANCODE_RIGHT:
            case SDL_SCANCODE_D:
                step = b.history() ? -1 : 1;
                break;
            case SDL_SCANCODE_RETURN:
            case SDL_SCANCODE_SPACE:
            case SDL_SCANCODE_E:
                ok = !e.key.repeat;
                break;
            case SDL_SCANCODE_ESCAPE:
            case SDL_SCANCODE_F1:
            case SDL_SCANCODE_F6:
            case SDL_SCANCODE_F7:
            case SDL_SCANCODE_F10:
                back = !e.key.repeat;
                break;
            default:
                break;
            }
        } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
            const int k = e.cbutton.button;
            if (k == SDL_CONTROLLER_BUTTON_A || k == SDL_CONTROLLER_BUTTON_B) {
                ok = (k == SDL_CONTROLLER_BUTTON_A) == bool(prompts::south);
                back = !ok;
            } else if (k == SDL_CONTROLLER_BUTTON_DPAD_UP)
                step = -1;
            else if (k == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                step = 1;
            else if (k == SDL_CONTROLLER_BUTTON_DPAD_LEFT)
                step = b.history() ? 1 : -1;
            else if (k == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
                step = b.history() ? -1 : 1;
            else if (k == SDL_CONTROLLER_BUTTON_START)
                back = true;
        } else if (e.type == SDL_MOUSEWHEEL)
            step = e.wheel.y > 0 ? -1 : 1;
        else if (e.type == SDL_MOUSEBUTTONDOWN) {
            int w, h, pw, ph;
            SDL_GetWindowSize(g_window, &w, &h);
            window_pixels(pw, ph);
            back = e.button.button == SDL_BUTTON_RIGHT;
            ok =
                e.button.button == SDL_BUTTON_LEFT &&
                (b.history() || b.select(e.button.x * pw / std::max(w, 1), e.button.y * ph / std::max(h, 1)));
        } else
            return e.type == SDL_KEYUP;
        if (b.panel == journey::Panel::atlas) {
            auto &reader = almanac::reader;
            if (back) {
                close_menu("Journey log");
                return true;
            }
            if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                int w,h,pw,ph;
                SDL_GetWindowSize(g_window,&w,&h);
                window_pixels(pw,ph);
                reader.click(e.button.x*pw/std::max(w,1),e.button.y*ph/std::max(h,1));
            } else if (ok) {
                reader.filter = !reader.filter;
                reader.change();
            } else if ((e.type==SDL_KEYDOWN && (e.key.keysym.scancode == SDL_SCANCODE_LEFT ||
                         e.key.keysym.scancode == SDL_SCANCODE_RIGHT || e.key.keysym.scancode == SDL_SCANCODE_A ||
                         e.key.keysym.scancode == SDL_SCANCODE_D)) ||
                       (e.type==SDL_CONTROLLERBUTTONDOWN && (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT ||
                         e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)))
                reader.change(step);
            else if (step) reader.move(step);
            menu_paint();
            return true;
        }
        if (back) {
            if (!b.armed) {
                close_menu("Return");
                return true;
            }
            b.armed = false;
        }
        if (step)
            b.move(step);
        if (ok && b.accept()) {
            auto key = b.panel == journey::Panel::write ? ps2::QuickKey::save : ps2::QuickKey::load;
            journey::confirmedCard = b.panel == journey::Panel::read && b.warning == b.row ? b.row : -1;
            journey::requested = b.row;
            g_note_wanted = true;
            close_menu("Journal");
            ps2::quick_request(key);
            return true;
        }
        menu_paint();
        return true;
    }
    return false;
}
