#pragma once

void prompt_keys(bool mouse = false) {
    for (unsigned i = 0; i < prompts::count; ++i) {
        const auto &list = g_keys.inputs[keymap::Cross + i];
        unsigned choice = 0;
        for (int input : list) {
            auto id = prompts::key(keymap::input_name(input));
            if (!id)
                continue;
            if (!choice)
                choice = id;
            if ((input >= keymap::kMouseLeft) == mouse) {
                choice = id;
                break;
            }
        }
        prompts::keys[i].store(choice, std::memory_order_relaxed);
    }
}

void prompt_device(SDL_GameController *pad = nullptr, bool mouse = false) {
    using prompts::Device;
    static const auto fixed = ps2::os::env("DQ5_PROMPTS");
    Device device = Device::keyboard;
    if (pad) {
        const auto t = SDL_GameControllerGetType(pad);
        device =
            (t == SDL_CONTROLLER_TYPE_PS3 || t == SDL_CONTROLLER_TYPE_PS4 || t == SDL_CONTROLLER_TYPE_PS5)
                ? Device::playstation
                : Device::xbox;
    }
    if (fixed == "xbox")
        device = Device::xbox;
    if (fixed == "ps")
        device = Device::playstation;
    if (pad)
        confirm::ps = device == Device::playstation;
    if (fixed == "keyboard")
        device = Device::keyboard;
    static bool using_mouse = false;
    if (device == Device::keyboard && mouse != using_mouse) {
        using_mouse = mouse;
        prompt_keys(mouse);
    }
    prompts::current.store(device, std::memory_order_relaxed);
}
