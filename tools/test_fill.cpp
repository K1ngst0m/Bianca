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
static void testFieldTriangles() {
    std::array<U, shapeWords * 2> shapes{};
    std::array<U, setupWords * 2> setups{};
    U *second = setups.data() + setupWords;
    setups[0] = 0xaa46;
    setups[6] = 0x31;
    setups[7] = 0x44206;
    std::copy_n(setups.data(), setupWords, second);
    second[0] |= 9;
    second[7] = 0x44210;
    shapes[shapeWords] = 1;
    shapes[shapeWords + 1] = 512;
    auto eligible = [&](bool snapshot = false) {
        return fieldTriangles(shapes.data(), 2, setups.data(), 2, snapshot);
    };
    check(eligible() && eligible(true));
    for (int i : {0, 3, 4, 6, 7, 24}) {
        const U bit = i == 24 ? 1u << 28 : i == 0 ? 1u << 14 : 1u;
        second[i] ^= bit;
        check(!eligible());
        second[i] ^= bit;
    }
    second[24] = 0xffffffffu;
    check(!eligible());
    second[14] = 0x13;
    check(eligible() && !eligible(true));
    second[16] = 2;
    check(!eligible());
    second[16] = 0;
    for (U bit : {1u, 256u, 1u << 16}) {
        shapes[shapeWords + 1] = bit | 512;
        check(!eligible());
    }
}
static void testEffects() {
    std::array<U, shapeWords * 2> p{};
    std::array<U, setupWords * 2> s{};
    p[1] = 1;
    p[shapeWords + 1] = 513;
    s[0] = 0xea5a;
    s[6] = 0x31;
    s[7] = 0x42302;
    s[14] = 0x13;
    s[24] = 0xffffffffu;
    auto *t = s.data() + setupWords;
    std::copy_n(s.data(), setupWords, t);
    t[7] = 0x48302;
    t[14] = 0x14;
    auto ok = [&] { return effectSprites(p.data(), 2, s.data(), 2); };
    check(ok());
    for (int i : {0, 3, 4, 6, 7, 14, 16, 24}) {
        t[i] ^= 1;
        check(!ok());
        t[i] ^= 1;
    }
    for (U tag : {0u, 2u, 257u, 0x80100001u}) {
        p[shapeWords + 1] = tag;
        check(!ok());
    }
}
int main() {
    testEffects();
    testFieldTriangles();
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
    for (Fill kind : {Fill::clear, Fill::alpha, Fill::dim}) {
        if (kind == Fill::dim) {
            setup[0] = 0xea48;
            setup[7] = 0x42302;
        }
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
    setup[0] = 0x268;
    setup[7] = 0x64210;
    setup[9] = 1;
    check(test() == Fill::none);
}
