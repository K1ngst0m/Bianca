// Compile with -std=c++20 -I "$runtime/include" -I "$runtime/src/gs/gpu".
// Exercise English dialogue and the Arabic HUD grid without a disc, card, window or graphics device.
#include "../shaders/skin.hpp"
#include <cassert>
using Ui = ps2::gs::gpu::skin::Ui;

static void englishDialogue(bool wide) {
    Ui ui;
    ui.firstMask = 4096;
    ui.english = {{12288, 12, 9}, {16384, 7, 4}};
    const uint64_t clip = (uint64_t(316) << 32) | (489u << 16);
    const float scale = wide ? .75f : 1.f;
    const float width = wide ? 15.75f : 21.0625f;
    auto draw = [&](float x, float y, unsigned glyph, bool shadow = false) {
        ps2::gs::Vertex v{};
        v.r = v.g = v.b = shadow ? 32 : 128;
        x = (x + (shadow ? 2.f : 0.f)) * scale;
        if (shadow) y += 2;
        float end = x + width, bottom = y + 23;
        uint32_t rec[28]{};
        rec[25] = ui.firstMask + glyph * 4096;
        ui.dialogue(rec, v, 9, clip, x, end, y, bottom);
        assert(rec[25] == ui.english[glyph].mask);
        return (x + end) * .5f / scale;
    };
    for (bool shadow : {true, false}) draw(48, 321, 0, shadow);
    // A narrow letter, then a word boundary. Shadow and ink advance together.
    const auto offset = draw(60, 321, 1, true) - draw(60, 321, 1);
    assert(offset > 1.999f && offset < 2.001f);
    const float next = draw(83, 321, 0);
    assert(next > 77.f && next < 78.f);
    assert(draw(48, 351, 0) == 54.f);
    assert(draw(160, 351, 0) == 166.f); // independent column
    ps2::gs::Vertex v{};
    uint32_t rec[28]{};
    rec[25] = ui.firstMask;
    float x = 48, end = x + width, y = 100, bottom = y + 23;
    ui.dialogue(rec, v, 10, 0, x, end, y, bottom);
    assert(x == 48 && end == x + width && rec[25] == ui.firstMask);
}

int main() {
    englishDialogue(false);
    englishDialogue(true);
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
