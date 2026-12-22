// Compile with -std=c++20 -I "$runtime/include" -I "$runtime/src/gs/gpu".
// Exercise the Arabic HUD grid without a disc, card, window or graphics device.
#include "../shaders/skin.hpp"
#include <cassert>
using Ui = ps2::gs::gpu::skin::Ui;

int main() {
    for (bool wide : {false, true}) {
        for (bool shadow : {false, true}) {
            const float scale = wide ? .75f : 1.f;
            const float offset = shadow ? 1.5f : 0.f;
            auto center = [&](int w, int h, float y, float x, unsigned code) {
                auto clip = uint64_t(int(w * scale) - 1) << 16 | uint64_t(h - 1) << 48;
                float left = (x + offset) * scale;
                float right = left + (code == 0x1008 ? (wide ? 11.4375f : 15.3125f) : 23.f * scale);
                Ui::alignFigure({code, 8.25f}, clip, shadow, left, right, y + offset);
                return (left + right) * .5f / scale - offset;
            };
            // Music and effects use different bearings. Moving the pointer
            // changes the source offsets, but never the two printed scales.
            float last = 0;
            for (unsigned i = 0; i != 5; ++i) {
                float note = center(288, 274, 24, 96 + i * 23, 0x8250 + i);
                float fx = center(288, 274, 46, 101 + i * 23, 0x8250 + i);
                float cursor = center(288, 274, 24, 84 + i * 23, 0x1008);
                assert(note == fx && cursor < fx - 8 && cursor > last + 8);
                last = note;
            }
            // The same units, tens and hundreds in a single battle panel
            // and the fourth card of the party strip behind a field menu.
            for (int col = 0; col < 3; ++col) {
                auto a = center(96, 90, 21, 36 + col * 11, 0x8250);
                auto b = center(336, 98, 46, 240 + 36 + col * 11 + 2, 0x8254);
                assert(a == b - 240);
                if (col) assert(a == center(96, 90, 63, 36 + col * 11 + 1, 0x8258));
            }
            assert(center(288, 274, 68, 120, 0x1008) > 125); // Stereo selector
        }
    }
}
