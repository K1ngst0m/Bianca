// Compile with -std=c++20 -I "$runtime/include" -I "$runtime/src/gs/gpu".
// Exercise English dialogue and the Arabic HUD grid without a disc, card, window or graphics device.
#include "../shaders/skin.hpp"
#include <cassert>
using Ui = ps2::gs::gpu::skin::Ui;

static void englishDialogue(bool wide) {
    Ui ui;
    ui.firstMask = 4096;
    ui.latin = {{12288, 12, 9}, {16384, 7, 4}};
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
        assert(rec[25] == ui.latin[glyph].mask);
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

static void arabicMenus(bool wide, bool shadow) {
    Ui ui;
    ui.codes = {0x8289, 0x828c, 0x826b, 0x8275, 0x8250, 0x8146, 0x8267, 0x826f, 0x826d, 0x82a0};
    ui.latin.resize(ui.codes.size(), {12288, 0, 10});
    ui.latin[0].advance = ui.latin[1].advance = 4;
    ui.latin[4] = ui.latin[9] = {};
    ui.figures.resize(ui.codes.size());
    ui.figures[4] = {0x8250, 8.25f};
    ui.figures[6] = {0x8267, 11.5f};
    const float scale = wide ? .75f : 1.f, offset = shadow ? 1.5f : 0.f;
    auto draw = [&](int w, int h, float row, float column, unsigned idx, bool handled = true) {
        ps2::gs::Vertex v{};
        v.r = v.g = v.b = shadow ? 40 : 128;
        const unsigned left = h == 230 ? 304 : h == 98 && column < 50 ? 352 : 172;
        const auto clip = left | uint64_t(left + int(w * scale) - 1) << 16 |
                          uint64_t(left == 352 ? 334 : 62) << 32 |
                          uint64_t((left == 352 ? 334 : 62) + h - 1) << 48;
        float x = left + (column + offset) * scale, end = x + 23 * scale;
        float y = (left == 352 ? 334 : 62) + row + offset, bottom = y + 19.9375f;
        uint32_t r[28]{};
        bool used = ui.compact(r, v, 1, clip, x, end, y, bottom, idx);
        assert(used == handled);
        if (handled && ui.latin[idx].mask) {
            assert(r[25] == 12288 && bottom - y == 18 && y == 62 + row + offset + 2.25f);
        }
        return ((x + end) * .5f - left) / scale - offset;
    };
    // Narrow letters use proportional advances in both lists.
    for (int h : {120, 270}) {
        float a = draw(176, h, 2, 39, 0);
        float b = draw(176, h, 2, 50, 1);
        float c = draw(176, h, 2, 72, 1);
        assert(b - a > 3 && b - a < 4 && c - b > 8);
    }
    // A two-member strip has the same dimensions as the profile.
    draw(176, 98, 24, 27, 6, false);
    draw(176, 98, 68, 48, 4, false);
    float l = draw(176, 98, 68, 56, 2);
    float v = draw(176, 98, 68, 66, 3);
    float n = draw(176, 98, 68, 88, 4);
    assert(l < v && v + 12 < n);
    draw(176, 98, 24, 56, 9);
    draw(96, 90, 21, 27, 6, false);
    // Different lengths, same units and separators.
    draw(176, 230, 156, 9, 4);
    draw(176, 230, 156, 19, 4);
    float units = draw(176, 230, 156, 30, 4);
    float colon = draw(176, 230, 156, 45, 5);
    float hp = draw(176, 230, 156, 58, 6);
    assert(draw(176, 230, 156, 68, 7) > hp + 8);
    assert(draw(176, 230, 178, 34, 4) == units);
    assert(draw(176, 230, 178, 46, 5) == colon);
    assert(draw(176, 230, 178, 59, 8) == hp);
    for (int i = 0; i < 8; ++i) units = draw(176, 230, 200, 10 + i * 10, 4);
    assert(draw(176, 230, 200, 92, 5) > units + 8);
}

int main() {
    englishDialogue(false);
    englishDialogue(true);
    for (bool wide : {false, true}) {
        for (bool shadow : {false, true}) {
            arabicMenus(wide, shadow);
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
