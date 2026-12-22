// c++ -std=c++20 tools/test_prompts.cpp -o test_prompts
#include "../pc/prompts.hpp"
#include <cassert>

int main() {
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
    current = Device::keyboard;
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
