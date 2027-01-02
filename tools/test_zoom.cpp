// h=.local/run/native/host
// c++ -std=c++20 -I "$h" -I "$h/../runtime/include" tools/test_zoom.cpp "$h/keymap.cpp" $(pkg-config --cflags --libs sdl2) -o test_zoom
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <fstream>
#include <sstream>
#include "keymap.hpp"
#include "ps2/os.hpp"
#include "../pc/zoom_bindings.hpp"

int main() {
    using namespace zoom;
    auto keys = keymap::defaults();
    assert(action(keys, SDL_SCANCODE_EQUALS) == closer);
    assert(action(keys, SDL_SCANCODE_KP_MINUS) == farther);
    assert(action(keys, SDL_SCANCODE_0) == restore);
    assert(action(keys, keymap::kWheelUp) == closer);
    keys.inputs[keymap::Circle].push_back(keymap::kWheelUp);
    assert(action(keys, keymap::kWheelUp) == -1);
    config.slots[closer][mouse].take = true;
    assert(action(keys, keymap::kWheelUp) == closer);
    config.active = false;
    assert(action(keys, SDL_SCANCODE_EQUALS) == -1);
    config.active = true;
    assert(!config.accepts(closer, primary, {SDL_SCANCODE_KP_MINUS}));
    assert(!config.accepts(restore, primary, {SDL_SCANCODE_F1}));
    assert(!config.accepts(closer, pad, {button(SDL_CONTROLLER_BUTTON_START), selectButton}));
    assert(!config.accepts(closer, pad, {button(SDL_CONTROLLER_BUTTON_Y), selectButton}));
    assert(!config.accepts(closer, pad, {axis(SDL_CONTROLLER_AXIS_RIGHTY, true)}));
    assert(config.accepts(closer, pad, {axis(SDL_CONTROLLER_AXIS_RIGHTX, true), selectButton}));
    assert(config.accepts(closer, pad, {button(SDL_CONTROLLER_BUTTON_A)}));
    assert(config.accepts(closer, pad, {axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, true)}));
    config.inverted = true;
    config.rate = 7;
    config.slots[closer][primary] = {};
    config.slots[farther][alternate] = {SDL_SCANCODE_P};
    Config loaded;
    std::istringstream good(config.encode());
    assert(loaded.decode(good) && loaded.encode() == config.encode());
    for (int bad : {-1, SDL_NUM_SCANCODES + 1, 2100000000}) {
        Config broken;
        broken.slots[closer][primary] = {bad};
        std::istringstream invalid(broken.encode());
        assert(!loaded.decode(invalid) && loaded.encode() == config.encode());
    }

    assert(SDL_Init(SDL_INIT_GAMECONTROLLER) == 0);
    int device = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                           SDL_CONTROLLER_BUTTON_MAX, 0);
    assert(device >= 0);
    auto *p = SDL_GameControllerOpen(device);
    assert(p);
    auto *j = SDL_GameControllerGetJoystick(p);
    auto press = [&](int b, bool down) {
        assert(SDL_JoystickSetVirtualButton(j, b, down) == 0);
        SDL_GameControllerUpdate();
        controller.release(p);
    };
    auto tilt = [&](int value) {
        assert(SDL_JoystickSetVirtualAxis(j, SDL_CONTROLLER_AXIS_RIGHTY, value) == 0);
        SDL_GameControllerUpdate();
        controller.release(p);
    };
    auto read = [&](int row) { return controller.read(p, config.slots[row][pad]); };
    tilt(-32768);
    assert(!read(closer));
    press(SDL_CONTROLLER_BUTTON_BACK, true);
    assert(read(closer) == 1 && !read(farther));
    assert(controller.stick(SDL_CONTROLLER_AXIS_RIGHTX));
    tilt(0);
    assert(!controller.stick(SDL_CONTROLLER_AXIS_RIGHTX));
    tilt(17000);
    assert(read(farther) > 0 && read(farther) < 1);
    tilt(0);
    press(SDL_CONTROLLER_BUTTON_RIGHTSTICK, true);
    assert(read(restore));
    press(SDL_CONTROLLER_BUTTON_BACK, false);
    assert(!read(restore) && controller.blocks(button(SDL_CONTROLLER_BUTTON_RIGHTSTICK)));
    press(SDL_CONTROLLER_BUTTON_RIGHTSTICK, false);
    assert(!controller.blocks(button(SDL_CONTROLLER_BUTTON_RIGHTSTICK)));
    config.slots[closer][pad] = {button(SDL_CONTROLLER_BUTTON_X), button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)};
    press(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, true);
    assert(!read(closer) && controller.blocks(button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)));
    press(SDL_CONTROLLER_BUTTON_X, true);
    assert(read(closer) && controller.blocks(button(SDL_CONTROLLER_BUTTON_X)));
    SDL_GameControllerClose(p);
    SDL_JoystickDetachVirtual(device);
    SDL_Quit();
}
