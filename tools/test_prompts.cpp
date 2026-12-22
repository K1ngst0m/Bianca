// c++ -std=c++20 tools/test_prompts.cpp -o test_prompts
#include "../pc/confirm.hpp"
#include <cassert>

static void confirm_button() {
    using namespace confirm;
    Picker pick;
    pick.begin(1u << bottom); // Entered with an intro or settings press held.
    assert(!pick.press(bottom, true) && !pick.pending);
    assert(!pick.press(bottom, false));
    assert(!pick.press(bottom, true) && pick.pending == bottom);
    assert(!pick.press(bottom, true)); // Repeat cannot accept.
    assert(!pick.press(right, true) && pick.pending == bottom); // No chords.
    pick.press(right, false);
    pick.press(bottom, false);
    assert(!pick.press(right, true) && !pick.pending); // Opposite retries.
    pick.press(right, false);
    assert(!pick.press(right, true));
    pick.press(right, false);
    assert(pick.press(right, true));
    pick.close();
    assert(!pick.open && !pick.pending && pick.asked);
    pick.begin(0);
    assert(!pick.press(bottom, true));
    pick.close(); // Shortcut or disconnect before the second press.
    assert(!pick.press(bottom, true) && !pick.pending);
}

int main() {
    confirm_button();
    using namespace prompts;
    assert(key("K") == 'K' && key("F12") == 212 && key("F25") == 0);
    assert(key("Enter") != key("Esc") && key("Mouse X2") != key("Mouse X1"));
    assert(!key("") && !key("unknown"));
    keys[triangle] = key("R");
    assert(cap(triangle) == 'R');
    current = Device::xbox;
    assert(cap(cross) == 256 && cap(circle) == 257 && cap(square) == 258 && cap(triangle) == 259);
    assert(cap(left) == 260 && cap(right) == 261);
    current = Device::playstation;
    assert(!cap(triangle));
    south = true;
    assert(cap(circle) == 262 && cap(cross) == 263 && !cap(triangle));
    current = Device::xbox;
    assert(cap(circle) == 256 && cap(cross) == 257 && cap(triangle) == 259);
    current = Device::keyboard;
    keys[circle] = key("Enter");
    keys[cross] = key("Esc");
    assert(cap(circle) == 128 && cap(cross) == 129);
    south = false;
    keys[triangle] = key("K");
    assert(cap(triangle) == 'K' && !cap(left));

    recognize(0x817e, "4", "5", true, 50);
    recognize(0x819b, "", "", true, 50);
    recognize(0x81a2, "", "", false, 50);
    for (unsigned i = 0; i < hints; ++i) assert(!active(i, 50));
    recognize(0x81a2, "\x8e\xdf\x90\xfa\x8a\x8f", "\x8d\x50", true, 80);
    assert(active(inspect, 80) && active(triangle, 80) && !active(inspectRTL, 80));
    assert(!active(inspect, 20) && !active(inspect, 90));
    recognize(0x81a2, "", "\xe4\xc5\xe4\x4d\xe4\xb8\xe4\x67\xe4\x81\xe4\x6e", true, 100);
    assert(active(inspectRTL, 100) && active(triangle, 100));
    recognize(0x819b, "", "\x83\x7b\x83\x5e\x83\x93", false, 101);
    recognize(0x81a0, "", " button", false, 101);
    recognize(0x817e, "", "\x8d\x50", false, 101);
    recognize(0x826b, "", "\x82\x50", true, 101);
    recognize('R', "", "1", true, 101);
    for (unsigned i = 0; i < count; ++i) assert(active(i, 101));
}
