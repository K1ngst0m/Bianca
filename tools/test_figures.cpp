// Compile with -std=c++20 -I "$runtime/include" -I "$runtime/src/gs/gpu".
// Exercise dialogue and the party HUD without a disc, card, window or graphics device.
#include "../shaders/skin.hpp"
#include <cassert>
using Ui = ps2::gs::gpu::skin::Ui;

static void partyGrid(bool wide, bool shadow) {
    Ui ui;
    const float scale = wide ? .75f : 1.f;
    const float offset = shadow ? 1.5f : 0.f;
    int cardTop = 290;
    auto draw = [&](int slot, unsigned code, float dx, int dy, bool expected) {
        const int top = slot < 0 ? cardTop : 334;
        const int w = slot < 0 ? 96 : 336;
        const int h = slot < 0 ? 90 : 98;
        const float base = slot < 0 ? 0.f : 80.f * slot;
        const auto clip = 28 | uint64_t(27 + w * scale) << 16 | uint64_t(top) << 32 | uint64_t(top + h - 1) << 48;
        float x = 28 + (base + dx + offset) * scale, y = float(top + dy) + offset;
        float end = x + (code == 0x1004 ? (wide ? 11.4375f : 15.3125f) : 15 * scale);
        float bottom = y + 19.9375f;
        ps2::gs::Vertex v{};
        v.r = v.g = v.b = shadow ? 40 : 128;
        uint32_t record[28]{};
        const bool ok = ui.partyStat(record, v, clip, code, x, end, y, bottom);
        assert(ok == expected);
        if (ok && code == 0x8146) assert(x == end);
        else if (ok) {
            assert(bottom - y == 22.5f && y + 1.25f == top + dy + offset);
            assert(Ui::statCode(record[25] - 1) == code);
        }
        return ((x + end) * .5f - 28) / scale - offset - base;
    };
    // Never reinterpret the already compact HP and MP in a patched edition.
    draw(0, 0x8250, 35, 24, false);
    for (unsigned i = 0; i < std::size(ui.stats); ++i) ui.stats[i] = {i + 1, 8.25f};
    auto check = [&](int slot) {
        const int row = slot < 0 ? 21 : 24;
        const int pitch = slot < 0 ? 21 : 22;
        draw(slot, 0x8251, 35, 0, false);
        draw(slot, 0x8146, 37, row + 2 * pitch, true);
        assert(draw(slot, 0x8267, 18, row, true) == draw(slot, 0x1004, 16, row + 2 * pitch, true));
        for (int col = 0; col < 3; ++col) {
            const float center = draw(slot, 0x8250, 35 + 16 * col, row, true);
            assert(center == 49 + 10 * col);
            assert(draw(slot, 0x824f, 34 + 16 * col, row + pitch, true) == center);
            if (col) assert(draw(slot, 0x8258, 35 + 16 * col, row + 2 * pitch, true) == center);
        }
    };
    // Battle content starts six units below the frame. Cover the native
    // selection lift and both extremes of the hit shake, then the field strip.
    for (int top : {270, 280, 290}) {
        for (int shake : {-2, 0, 2}) {
            cardTop = top + shake;
            check(-1);
        }
    }
    for (int slot = 0; slot < 4; ++slot) check(slot);
}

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

static void battleLine(bool wide, bool shadow) {
    Ui ui;
    ui.firstMask = 4096;
    // One upper-case letter, two digits and punctuation from the compact font.
    ui.latin = {{24576, 13, 10}, {28672, 12, 9}, {32768, 12, 9}, {36864, 8, 4}};
    const float scale = wide ? .75f : 1.f;
    const int left = wide ? 70 : 8;
    for (int shake : {-2, 0, 2}) {
        const auto clip = uint64_t(342 + shake) << 32 | uint64_t(left + 496 * scale - 1) << 16 | left;
        ps2::gs::Vertex v{};
        v.r = v.g = v.b = shadow ? 40 : 128;
        float prior = 0;
        for (unsigned i = 0; i < 4; ++i) {
            float x = left + (48 + i * 12 + (i ? 1 : 0) + (shadow ? 1.5f : 0.f)) * scale;
            float y = 363 + shake + (shadow ? 1.5f : 0.f);
            float end = x + 15 * scale, bottom = y + 19;
            uint32_t r[28]{};
            r[25] = ui.firstMask + i * 4096;
            ui.dialogue(r, v, 9, clip, x, end, y, bottom);
            assert(r[25] == ui.latin[i].mask);
            assert(y == 362.375f + shake + (shadow ? 1.5f : 0.f));
            const float displayWidth = (end - x) * (444.f * 4 / 3 / 512) / scale;
            assert(bottom - y == 20.25f && std::abs(displayWidth - (bottom - y)) < .001f);
            if (i == 2) assert(std::abs(x - prior - 10.125f * scale * Ui::battleAspect) < .001f);
            prior = x;
        }
    }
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

template<int Side> static void coverage() {
    std::array<unsigned char, Side * Side> src{};
    auto blank = typography::raster<Side>(src.data());
    assert(blank == typography::Tile{});
    src.back() = 255;
    auto fine = typography::raster<Side>(src.data());
    assert(fine.back() > 0 && fine.front() == 0);
    src.fill(255);
    auto full = typography::raster<Side>(src.data());
    assert(std::all_of(full.begin(), full.end(), [](unsigned char c) { return c == 255; }));
}

static void fontSwitch() {
    Ui ui;
    ui.firstMask = 1024;
    std::vector<uint32_t> words(ui.firstMask + 3 * 4096);
    std::fill(words.end() - 4096, words.end(), 0xffffffffu);
    ui.pixelBank(words);
    assert(ui.pixelCount == 3 && words.size() % 1024 == 0);
    assert(words[ui.firstPixel] == 0 && words[ui.firstPixel + 2 * 64] == 0xffffffffu);
    ui.codes = {0x8372, 0x8341};
    ui.kana = {0, ui.firstMask + 8192};
    ps2::gs::Vertex v{};
    v.r = 128;
    ui.codes.insert(ui.codes.end(), {0x8293, 0x8362});
    ui.kana.resize(ui.codes.size());
    uint32_t record[28]{};
    for (float scale : {1.f, .75f}) {
        auto space = [&](unsigned i, float x) {
            return ui.wordSpace(record, v, 1, 42, x * scale, 15 * scale, 342, 19, i);
        };
        assert(!space(2, 46) && space(3, 55));
        assert(!space(0, 46) && !space(3, 62));
        assert(!space(2, 46) && !space(3, 100));
    }
    auto draw = [&](unsigned idx, float x, uint64_t frame) {
        float end = x + 11.25f, y = 80, bottom = y + 19.9375f;
        uint32_t r[28]{};
        r[25] = ui.firstMask + 4096 * idx;
        ui.typeset(r, v, frame, 42, x, end, y, bottom);
        assert(y == 80 && end - x == 11.25f);
        return r[25];
    };
    for (bool ds : {false, true, false}) {
        typography::pixel = ds;
        unsigned base = ds ? 0x80000000u | ui.firstPixel : ui.firstMask;
        unsigned stride = ds ? 64 : 4096;
        assert(draw(0, 168, 1) == base);
        assert(draw(1, 180, 1) == base + 2 * stride); // name
        assert(draw(1, 180, 2) == base + stride);     // punctuation
    }
}

static void japaneseMessage(bool wide, bool shadow) {
    Ui ui;
    ui.japanese = true;
    ui.firstMask = 4096;
    ui.codes = {0x8175, 0x82a8};
    ps2::gs::Vertex v{};
    v.r = v.g = v.b = shadow ? 32 : 128;
    const float scale = wide ? .75f : 1.f;
    const float width = wide ? 15.75f : 21.0625f;
    const unsigned left = wide ? 70 : 8;
    const uint64_t clip = left | uint64_t(511 - left) << 16 | uint64_t(316) << 32 | uint64_t(447) << 48;
    auto draw = [&](unsigned i, float dx, int line) {
        float x = left + (24 + dx + (shadow ? 2 : 0)) * scale, end = x + width;
        float y = 318 + 30 * line + (shadow ? 2 : 0), bottom = y + 23;
        uint32_t r[28]{};
        r[25] = ui.firstMask + i * 4096;
        ui.typeset(r, v, line, clip, x, end, y, bottom);
        return std::pair{x, end - x};
    };
    const auto [quote, qw] = draw(0, 18, 0);
    const auto [kana, kw] = draw(1, 30, 0);
    // Rightmost quote ink must clear the next cell even with its shadow.
    assert(quote + qw * 119 / 128 + 2 * scale < kana + kw * 17 / 128);
    assert(kw < width && kana == draw(1, 30, 1).first);
    assert(draw(1, 52, 0).first > kana + kw);
    ui.japanese = false;
    assert(draw(1, 30, 0).second == width);
}

static void reveal() {
    Ui ui;
    ui.firstMask = 4096;
    ui.latin = {{8192, 12, 9}};
    const uint64_t clip = (uint64_t(316) << 32) | (489u << 16);
    ps2::gs::Vertex v{};
    v.r = 128;
    std::array<float, 34> positions{};
    for (unsigned n = 1; n <= positions.size(); ++n) {
        typography::pixel = n % 2;
        for (unsigned i = 0; i < n; ++i) {
            float x = 16 + 12 * i + 12 * (i / 7), end = x + 21.0625f, y = 321, bottom = y + 23;
            uint32_t r[28]{};
            r[25] = ui.firstMask;
            ui.typeset(r, v, n, clip, x, end, y, bottom);
            if (i + 1 < n) assert(positions[i] == x);
            positions[i] = x;
            assert(x >= 0 && end <= 512 && y == 319 && bottom == 346);
        }
    }
    typography::pixel = false;
}

int main() {
    coverage<56>();
    coverage<64>();
    coverage<128>();
    fontSwitch();
    reveal();
    englishDialogue(false);
    englishDialogue(true);
    for (bool wide : {false, true}) {
        for (bool shadow : {false, true}) {
            japaneseMessage(wide, shadow);
            partyGrid(wide, shadow);
            battleLine(wide, shadow);
            arabicMenus(wide, shadow);
            const float scale = wide ? .75f : 1.f;
            const float offset = shadow ? 1.5f : 0.f;
            Ui ui;
            uint64_t frame = 1;
            auto center = [&](int w, int h, float y, float x, unsigned code) {
                auto clip = uint64_t(int(w * scale) - 1) << 16 | uint64_t(h - 1) << 48;
                float left = (x + offset) * scale;
                float right = left + (code == 0x1008 ? (wide ? 11.4375f : 15.3125f) : 23.f * scale);
                ui.alignFigure({code, 8.25f}, frame, clip, shadow, left, right, y + offset);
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
            assert(center(272, 76, 24, 96, 0x8250) == center(272, 76, 46, 101, 0x8250));
            ++frame;
            // In the shop these two glyphs mean 35, not volume levels 3 and 5.
            for (int row : {24, 46}) {
                auto tens = center(288, 274, row, 175, 0x8252);
                auto units = center(288, 274, row, 185, 0x8254);
                assert(units - tens == 10 && tens > 175 && units < 190);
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
