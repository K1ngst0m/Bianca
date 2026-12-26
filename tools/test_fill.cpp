// Original synthetic geometry. This test needs no window, driver or disc.
#include "../shaders/fill.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>

using namespace bianca::draw;
using U = std::uint32_t;
void check(bool condition) {
    if (!condition)
        std::abort();
}
int main() {
    std::array<U, shapeWords * 2> pair{};
    std::array<U, 40> setup{};
    const U w = 320, h = 224;
    pair[1] = 1;
    pair[3] = w - 1 + ((h - 1) << 16);
    pair[6] = std::bit_cast<U>(float(w));
    pair[7] = std::bit_cast<U>(float(h));
    pair[13] = 0x12345678;
    pair[24] = 2;
    std::copy_n(pair.begin(), shapeWords, pair.begin() + shapeWords);
    auto *other = pair.data() + shapeWords;
    other[1] |= 512;
    other[2] += 2048;
    other[3] += 2048;
    setup[0] = 0x200;
    setup[2] = w / 64;
    setup[5] = 4096;
    setup[6] = 0x31;
    setup[7] = 0x100;
    setup[10] = (w - 1) << 16;
    setup[11] = (h - 1) << 16;
    auto test = [&](unsigned n = 2) { return match(pair.data(), setup.data(), n); };
    for (Fill kind : {Fill::clear, Fill::alpha}) {
        if (kind == Fill::alpha) {
            setup[0] = 0x268;
            setup[7] = 0x64210;
        }
        check(test() == kind && test(1) == kind && test(0) == Fill::none && test(3) == Fill::none);
        for (auto &slot : {0, 1, 2, 3, 4, 5, 6, 7, 13, 24}) {
            other[slot] ^= 1;
            check(test() == Fill::none && test(1) == kind);
            other[slot] ^= 1;
        }
        for (auto i : {0, 1, 2, 3, 4, 5, 6, 7}) {
            pair[i] ^= 1;
            check(test(1) == Fill::none);
            pair[i] ^= 1;
        }
        for (auto i : {1, 2, 3, 4, 5, 6, 10, 11}) {
            setup[i] ^= 1;
            check(test() == Fill::none);
            setup[i] ^= 1;
        }
        auto z = setup[5];
        for (auto invalid : {0u, 32u, 16352u, 16384u, 0xffffffe0u}) {
            setup[5] = invalid;
            check(test() == Fill::none);
        }
        setup[5] = z;
        for (U flag : {2u, 4u, 8u, 32u, 64u, 128u, 512u, 4096u}) {
            setup[0] ^= flag;
            check(test() == Fill::none);
            setup[0] ^= flag;
        }
        setup[7] ^= 1u << 28;
        check(test() == Fill::none);
    }
    setup[7] = 0x64210;
    setup[9] = 1;
    check(test() == Fill::none);
}
