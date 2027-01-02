#pragma once
#include "control_input.hpp"
bool handle_input(const SDL_Event &e) {
    if ((e.type == SDL_KEYUP && e.key.keysym.scancode == SDL_SCANCODE_F4) ||
        (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST))
        g_battle_key.store(false);
    if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
        g_wheel_up_until = g_wheel_down_until = 0;
        for (auto &input : g_resume)
            input.suspend();
    }
    if ((e.type == SDL_KEYDOWN || e.type == SDL_CONTROLLERBUTTONDOWN) &&
        !(SDL_GetWindowFlags(g_window) & SDL_WINDOW_INPUT_FOCUS))
        return true;
    if (e.type == SDL_KEYDOWN && !e.key.repeat)
        prompt_device();
    if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEWHEEL)
        prompt_device(nullptr, true);
    if (g_pads[0] && (e.type == SDL_CONTROLLERBUTTONDOWN ||
                      (e.type == SDL_CONTROLLERAXISMOTION && std::abs(int(e.caxis.value)) > 16000))) {
        auto source = e.type == SDL_CONTROLLERBUTTONDOWN ? e.cbutton.which : e.caxis.which;
        if (SDL_GameControllerFromInstanceID(source) == g_pads[0])
            prompt_device(g_pads[0]);
    }
    if (books::view().page == books::repair) {
        if (g_menu.is_open() &&
            ((e.type == SDL_KEYDOWN && !e.key.repeat &&
              (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_ESCAPE || e.key.keysym.sym == SDLK_SPACE ||
               e.key.keysym.sym == SDLK_KP_ENTER)) ||
             (e.type == SDL_CONTROLLERBUTTONDOWN &&
              (e.cbutton.button == SDL_CONTROLLER_BUTTON_A || e.cbutton.button == SDL_CONTROLLER_BUTTON_B)) ||
             (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT))) {
            books::restart = true;
            ps2::halt("Return to title, DS content missing");
            close_menu("Return to title");
        }
        return e.type == SDL_KEYDOWN || e.type == SDL_KEYUP;
    }
    if (confirm::alert) {
        if (g_menu.is_open() && SDL_TICKS_PASSED(SDL_GetTicks(), g_menu_opened_ticks + 500) &&
            ((e.type == SDL_KEYDOWN && !e.key.repeat &&
              (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER ||
               e.key.keysym.sym == SDLK_SPACE)) ||
             (e.type == SDL_CONTROLLERBUTTONDOWN &&
              (e.cbutton.button == SDL_CONTROLLER_BUTTON_A || e.cbutton.button == SDL_CONTROLLER_BUTTON_B)) ||
             (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT))) {
            confirm::alert = confirm::clear;
            close_menu("Quick save warning acknowledged");
        }
        return e.type == SDL_KEYDOWN || e.type == SDL_KEYUP || e.type == SDL_CONTROLLERBUTTONDOWN ||
               e.type == SDL_CONTROLLERBUTTONUP || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP;
    }
    if (confirm::picker.open && confirm_event(e))
        return true;
    if (mapping::event(e))
        return true;
    if (!g_menu.is_open() && books::view().page == books::home &&
        (e.type == SDL_MOUSEMOTION || (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT))) {
        int x = 0, y = 0, w = 0, h = 0, pw = 0, ph = 0;
        SDL_GetMouseState(&x, &y);
        SDL_GetWindowSize(g_window, &w, &h);
        window_pixels(pw, ph);
        unsigned hit = books::commands.hit(x * pw / std::max(1, w), y * ph / std::max(1, h));
        if (e.type == SDL_MOUSEBUTTONDOWN) {
            // The mouse is also mapped to Circle. Consume its mapped
            // press so a disabled row cannot confirm the current one.
            if (hit && books::selectable(hit - 1, books::view()))
                books::pointer = hit + 8;
            else
                books::pointer = 0;
        } else if (hit && books::selectable(hit - 1, books::view()) && books::pointer.load() < 8)
            books::pointer = hit;
    }
    return false;
}
