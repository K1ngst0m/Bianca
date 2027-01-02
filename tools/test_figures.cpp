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

static void translatedChoices(bool wide) {
    Ui ui;
    ui.commandSize = 1.125f;
    ui.translatedMenus = true;
    ui.latin = {{4096,13,8},{8192,11,6}};
    const float scale = wide ? .75f : 1.f;
    for (int w : {96,160}) {
        const int top = w == 96 ? 110 : 54;
        const uint64_t clip = (uint64_t(top) << 32) | (uint64_t(w * scale - 1) << 16);
        auto draw = [&](int col, int row, bool shadow, bool expected) {
            ps2::gs::Vertex v{};
            v.r = v.g = v.b = shadow ? 40 : 128;
            const float shift = shadow ? 1.5f : 0;
            float x = (34 + 17 * col + shift) * scale, end = x + 15 * scale;
            float y = top + row + shift, bottom = y + 19.9375f;
            uint32_t rec[28]{};
            bool changed = ui.commandLabel(rec,v,1,clip,x,end,y,bottom,col);
            assert(changed == expected);
            return (x + end) * .5f / scale - shift;
        };
        for (bool shadow : {false,true}) {
            const float first = draw(0,2,shadow,true);
            const float second = draw(1,2,shadow,true);
            assert(first == 36.5f && second - first == 7.875f);
            assert(draw(0,24,shadow,true) == first);
            draw(0,21,shadow,false);
        }
        ui.translatedMenus = false;
        draw(0,2,false,false);
        ui.translatedMenus = true;
    }
}

static void enemyPlate(bool wide) {
    Ui ui;
    ui.translatedMenus = true;
    ui.latin = {{4096, 16, 10}};
    const float scale = wide ? .75f : 1.f;
    for (int span : {80, 112, 144, 192}) {
        const int width = int(span * scale) + int(wide);
        const int left = wide ? 212 : 197;
        const auto clip = left | uint64_t(left + width - 1) << 16 | uint64_t(102) << 32 | uint64_t(127) << 48;
        for (bool shadow : {false, true}) {
            ps2::gs::Vertex v{};
            v.r = v.g = v.b = shadow ? 40 : 128;
            const float offset = shadow ? 1.5f : 0.f;
            float last = 0;
            // Original positions run past the clip, including the final count.
            for (int col = 0; col < (span - 32) / 8; ++col) {
                float x = left + (17 + col * 16 + offset) * scale, end = x + 15 * scale;
                float y = 102 + offset, bottom = y + 19.9375f;
                uint32_t rec[28]{};
                ui.translatedMenus = false;
                assert(!ui.commandLabel(rec, v, 1, clip, x, end, y, bottom, 0));
                ui.translatedMenus = true;
                const auto tall = clip + (uint64_t(311) << 48);
                // An unrelated taller window must not acquire the plate's layout.
                if (!shadow && !col) assert(!ui.commandLabel(rec, v, 1, tall, x, end, y, bottom, 0));
                assert(ui.commandLabel(rec, v, 1, clip, x, end, y, bottom, 0));
                assert(rec[25] == 4096 && x > last && x >= left && end <= left + width);
                assert(y >= 102 && bottom <= 128);
                last = x;
                // The last two native draws use much taller scissors.
                // Their output must match the open plate, down to the
                // final digit and the offset of its shadow.
                for (int pass : {1, 2, 3}) {
                    const auto lower = uint64_t(pass == 1 ? 438 : 213);
                    const auto closing = (clip & 0x0000ffffffffffffull) | (lower << 48);
                    float a = left + (17 + col * 16 + offset) * scale, b = a + 15 * scale;
                    float c = 102 + offset, d = c + 19.9375f;
                    uint32_t out[28]{};
                    bool placed = ui.commandLabel(out, v, 1 + pass * 2, closing, a, b, c, d, 0);
                    assert(placed == (pass < 3));
                    if (placed) assert(out[25] == rec[25] && a == x && b == end && c == y && d == bottom);
                }
            }
        }
    }
}

static void tacticsMenu(bool wide, bool shadow) {
    using namespace typography;
    const float sx = wide ? .75f : 1.f;
    const float offset = shadow ? 1.5f : 0.f;
    const int left = wide ? 142 : 104;
    const auto clip = left | uint64_t(left + 144 * sx - 1) << 16 | uint64_t(67) << 32 | uint64_t(252) << 48;
    for (bool japanese : {false, true}) {
        Ui ui;
        ui.translatedMenus = japanese;
        ui.tacticsEnglish = true;
        ui.commandSize = japanese ? 1.125f : .96f;
        ui.firstMask = 4096;
        ui.latin = {{4096, 9, 10}, {8192, 9, 4}};
        ui.dsSteps = {8, 3};
        ui.dsOffsets = {1, 2};
        for (char ch : std::string_view("TacticsPlan"))
            ui.dialogueCells[ch + (ch >= 'a' ? 0x8220 : 0x821f)] = {0, 9};
        for (Style face : {hd, ds}) {
            style = face;
            auto draw = [&](int row, int col, int glyph) {
                ps2::gs::Vertex v{};
                v.r = v.g = v.b = shadow ? 40 : 128;
                uint32_t rec[28]{};
                float x = left + ((row == 1 ? 40 : 32) + col * (japanese ? 16 : 8) + offset) * sx;
                float end = x + 15 * sx, y = 67 + row + offset, bottom = y + 19.9375f;
                assert(ui.commandLabel(rec, v, 1, clip, x, end, y, bottom, glyph));
                assert(rec[25] == ui.latin[glyph].mask && bottom - y <= 22);
                return ((x + end) * .5f - left) / sx - offset;
            };
            const int length = japanese ? 4 : 7;
            const float first = draw(1, 0, 0);
            float last = first;
            for (int i = 1; i < length; i++) last = draw(1, i, 0);
            assert(std::abs(first + last - 144) < .001f);
            const float start = draw(24, 0, 0);
            const float narrow = draw(24, 1, 1);
            const float next = draw(24, 2, 0);
            const float spaced = draw(24, 4, 0);
            assert(narrow > start && next > narrow && spaced - next > narrow - start + 3);
            assert(draw(156, 0, 0) == start);
        }
    }
    style = hd;
}

static void bitmapSize(bool wide) {
    using namespace typography;
    Ui ui;
    ui.firstMask = 4096;
    ui.latin = {{8192, 13, 9}};
    ui.dsSteps = {0, 9};
    ui.dsOffsets = {0, 16384};
    ui.dialogueCells['A'] = {0,13};
    const float sx = wide ? .75f : 1.f;
    auto draw = [&](bool battle, Style face, int col) {
        style = face;
        const int span = battle ? 496 : 490;
        const int top = battle ? 342 : 316;
        const auto clip = (uint64_t(top) << 32) | (uint64_t(span * sx - 1) << 16);
        const float width = battle ? 15 * sx : wide ? 15.75f : 21.0625f;
        float x = (32 + 13 * col) * sx, y = top + 5;
        float end = x + width, bottom = y + (battle ? 19 : 23);
        ps2::gs::Vertex v{};
        v.r = v.g = v.b = 128;
        uint32_t r[28]{};
        r[25] = ui.firstMask;
        ui.typeset(r,v,1,clip,x,end,y,bottom);
        assert(r[25] == (face == ds ? alternate | (battle ? 0x40000000u : 0u) | 16384u : 8192u));
        const float size = battle ? (face == ds ? 21.6f : 20.25f) : (face == ds ? 32.4f : 27.f);
        if (battle && face == ds) assert(size * 11 / 14 + 1.5f < 21);
        assert(std::abs(bottom - y - size) < .001f);
        assert(std::abs((bottom + y) * .5f - (top + 5 + (battle ? 9.5f : 11.5f))) < .001f);
        return (x + end) * .5f / sx;
    };
    for (Style face : {hd,ds}) {
        const float first = draw(false,face,0);
        const float step = draw(false,face,1) - first;
        assert(std::abs(step - ui.dimensions('A').at(face)) < .001f);
        const float start = draw(true,face,0);
        const float pitch = draw(true,face,1) - start;
        const float expected = face == ds ? 10.8f * Ui::battleAspect + LatinBitmap::tracking
                                          : 10.125f * Ui::battleAspect;
        assert(std::abs(pitch - expected) < .001f);
    }
    style = hd;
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

static void compactWisdom(bool wide, bool shadow) {
    Ui ui;
    ui.firstMask = 4096;
    ui.latin = {{8192, 9, 16}, {12288, 9, 4}, {16384, 9, 8}};
    const float scale = wide ? .75f : 1.f;
    const unsigned left = wide ? 70 : 8;
    const auto clip = uint64_t(342) << 32 | uint64_t(left + 496 * scale - 1) << 16 | left;
    ps2::gs::Vertex v{};
    v.r = v.g = v.b = shadow ? 40 : 128;
    float previous = 0;
    for (unsigned i = 0; i < 3; ++i) {
        float x = left + (48 + i * 9 + (shadow ? 1.5f : 0.f)) * scale;
        float end = x + 15 * scale, y = shadow ? 364.5f : 363.f, bottom = y + 19;
        uint32_t r[28]{};
        r[25] = ui.firstMask + i * 4096;
        ui.dialogue(r, v, 1, clip, x, end, y, bottom);
        const float width = ui.latin[i].advance * 20.25f / 18 * Ui::battleAspect * scale;
        const float start = (x + end - width) / 2;
        if (i) assert(std::abs(start - previous) < .001f);
        previous = start + width;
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

static void italianText(bool wide, bool shadow) {
    Ui ui;
    using namespace typography;
    const float scale = wide ? .75f : 1.f;
    const float offset = shadow ? 1.5f : 0.f;
    ps2::gs::Vertex v{};
    v.r = v.g = v.b = shadow ? 40 : 128;
    ui.italianMenus = true;
    ui.codes = {0x8289, 0x82dd, 0x8253, 0x8372, 0x8341, 0x8393, 0x834a, 0x8362, 0x82e8, 0x82f1};
    ui.latin = {{4096, 9, 4}, {8192, 10, 9}, {12288, 9, 9}};
    ui.kana = {0, 16384, 0, 0, 20480, 0, 0, 0, 24576, 28672};
    ui.dsOffsets = {0, 4096, 8192, 12288};
    ui.dsSteps = {0, 2.57f, 6.43f, 7.71f};
    uint32_t rec[28]{};
    for (Style font : {hd, ds}) {
        auto menu = [&](int pos, unsigned i) {
            float x = (pos + offset) * scale, end = x + 15 * scale;
            float y = 78 + offset, bottom = y + 19.9375f;
            rec[25] = 4096 * i;
            assert(ui.dialogue(rec, v, 1, 0, x, end, y, bottom, font) == LatinBitmap::command);
            assert(rec[25] == ui.latin[i].mask);
            return (x + end) * .5f / scale - offset;
        };
        const float first = menu(32, 0);
        const float next = menu(40, 0);
        assert(next - first < 5 && next - first > 3);
        assert(menu(56, 1) - next > 9); // word space
        assert(std::abs(menu(112, 0) - first - 80) < .001f); // second column
        assert(std::abs(menu(144, 2) - 148) < .001f && std::abs(menu(152, 2) - 156) < .001f); // aligned digits
        assert(std::abs(menu(160, 0) - first - 128) < .001f);

        // Italian encounter text uses a shorter blank before an enemy
        // name than the victory message. Preserve both word boundaries.
        auto battle = [&](int top, int pos) {
            const auto clip = uint64_t(top) << 32 | uint64_t(int(496 * scale) - 1) << 16;
            float x = (pos + offset) * scale, end = x + 15 * scale;
            float y = top + offset, bottom = y + 19;
            rec[25] = 0;
            assert(ui.dialogue(rec, v, 2, clip, x, end, y, bottom, font) == LatinBitmap::battle);
            return (x + end) * .5f / scale - offset;
        };
        for (int top : {316, 342}) {
            const float a = battle(top, 48);
            const float b = battle(top, 57);
            const float c = battle(top, 72);
            assert(c - b > b - a + 3);
        }
    }
    auto name = [&](unsigned i, float pos, float height, bool space, float correction) {
        rec[25] = i * 4096;
        float shift = 0;
        const bool blank = ui.wordSpace(rec, v, 2, 42, pos * scale, 15 * scale, 342, height, i, shift);
        assert(blank == space && shift == correction * scale);
        return rec[25];
    };
    name(3, 48, 19, false, 0);
    assert(name(4, 65, 19, false, 0) == ui.kana[4]);
    name(5, 74, 19, false, 7);
    name(6, 90, 19, false, 7);
    name(7, 106, 19, true, 0);
    name(3, 48, 19, false, 0);
    name(7, 64, 19, false, 0); // small tsu inside a name
    name(0, 48, 19, false, 0);
    assert(name(1, 57, 19, false, 0) != ui.kana[1]);
    name(7, 67, 19, true, 0);
    name(3, 36, 19.9375f, false, 0);
    assert(name(8, 52, 19.9375f, false, 0) == ui.kana[8]);
    assert(name(9, 60, 19.9375f, false, 8) == ui.kana[9]);
    assert(ui.battleRow(316, int(496 * scale)));
    ui.italianMenus = false;
    assert(!ui.battleRow(316, int(496 * scale)));
}

static void fontSwitch() {
    Ui ui;
    ui.firstMask = 1024;
    ui.codes = {0x8372, 0x8341};
    ui.kana = {0, ui.firstMask + 8192};
    ps2::gs::Vertex v{};
    v.r = 128;
    ui.codes.insert(ui.codes.end(), {0x8293, 0x8362});
    ui.kana.resize(ui.codes.size());
    uint32_t record[28]{};
    for (float scale : {1.f, .75f}) {
        auto space = [&](unsigned i, float x) {
            float shift = 0;
            return ui.wordSpace(record, v, 1, 42, x * scale, 15 * scale, 342, 19, i, shift);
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
    using namespace typography;
    static_assert(selected("", 1) == ds && selected("", 2) == hd);
    static_assert(selected("hd", 1) == hd && selected("ds", 0) == ds);
    static_assert(cycle(hd, -1) == ds && cycle(ds, 1) == hd);
    style = ds;
    assert(draw(0, 168, 3) == ui.firstMask); // Older banks fall back to HD.
    ui.dsOffsets = {16384, 20480};
    assert(draw(0, 168, 4) == (alternate | 16384));
    assert(draw(1, 180, 4) == ui.firstMask + 8192); // A kana alias keeps the resolved outline.
    assert(draw(1, 180, 5) == (alternate | 20480));
    style = hd;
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
        typography::style = typography::Style(n % typography::count);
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
    typography::style = typography::hd;
}

static void nameBox() {
    using namespace bianca;
    Line line{};
    line.key.source = Source::scenario;
    line.speaker = {Attribution::label, "Bianca", {}, {}};
    const std::string_view visible = "[Bianca: Hello";
    assert(speaker::identify(line, visible, false).count == 6);
    assert(speaker::identify(line, "\x83\x72\x81\x75", false).count == 1);
    assert(speaker::identify(line, "\xe4\x51\x81\x46", true).rtl);
    assert(!speaker::identify(line, "No label", false));
    assert(!speaker::identify(line, "\x81\x96\x81\x75", false));
    assert(!speaker::identify(line, "Name\nOther: Hello", false));
    line.anonymous = true;
    assert(!speaker::identify(line, visible, false));
    line.anonymous = false;
    for (auto source : {Source::battle, Source::system, Source::generated, Source::unknown}) {
        line.key.source = source;
        assert(!speaker::identify(line, visible, false));
    }
    line.key.source = Source::scenario;
    Ui ui;
    ui.dialogueCells['W'] = {0, 21.f};
    constexpr uint64_t clip = (uint64_t(308) << 32) | (uint64_t(431) << 48);
    uint32_t rec[28]{};
    float y = 308;
    speaker::publish(speaker::identify(line, std::string(40, 'W') + ": Hello", false));
    assert(!ui.windowTop(rec, clip, 88, 424, y, 324));
    assert(y == 308);
    journey::speakerBox = true;
    assert(!ui.windowTop(rec, clip, 88, 424, y, 322)); // opening animation
    assert(ui.windowTop(rec, clip, 88, 424, y, 324));
    assert(y == 308 - rim::name_rise && ui.tab.width == 424 && ui.tab.fit < .5f);
    ps2::gs::Vertex v{};
    v.r = 128;
    for (int i = 0; i < 40; ++i) {
        journey::Letter letter{90 + i * 15.75f, 318, 15.75f, 23, 0};
        assert(ui.credit(v, ui.drawSerial, uint64_t(316) << 32, 'W', letter));
        assert(letter.tabX + letter.tabW < 88 + .75f * ui.tab.width && letter.tabY < 308);
    }
    journey::Letter colon{400, 318, 10, 23, 0}, first{410, 318, 10, 23, 0};
    assert(ui.credit(v, ui.drawSerial, uint64_t(316) << 32, ':', colon) && !colon.tabW);
    first.otherDx = -42;
    assert(ui.credit(v, ui.drawSerial, uint64_t(316) << 32, 'H', first));
    auto second = first;
    second.x += 12;
    second.otherDx -= 4;
    assert(ui.credit(v, ui.drawSerial, uint64_t(316) << 32, 'e', second));
    assert(second.tabX - first.tabX == 12);
    second.replay(typography::ds);
    assert(second.tabX - first.tabX == 8);
    assert(first.tabX == 90 && first.tabY == 318 + rim::body_drop);
    assert(!ui.credit(v, ui.drawSerial + 1, uint64_t(316) << 32, 'H', first));
    // A short name retains the body size and moves down inside the rounded cap.
    speaker::publish(speaker::identify(line, "WWW: Hello", false));
    y = 308;
    assert(ui.windowTop(rec, clip, 88, 424, y, 324));
    assert(ui.tab.fit == 1 && ui.tab.padding >= rim::name_margin);
    journey::Letter name{88, 318, 15.75f, 23, 0};
    assert(ui.credit(v, ui.drawSerial, uint64_t(316) << 32, 'W', name));
    assert(name.tabH == name.h && name.tabW == name.w && name.tabY > y + rim::depth);
    assert(name.tabX > 88 + 12 * ui.tab.sx);
    speaker::publish({});
    journey::speakerBox = false;
}

// The next message can start on row three while the first two rows
// still show the last message. Both credits remain in the source.
static void scrollingRows() {
    bianca::Line line{};
    line.key.source = bianca::Source::scenario;
    line.speaker = {bianca::Attribution::label, "A", {}, {}};
    const std::string next = "[A: Three\n[Four";
    const std::string both = "[A: One\n[Two\n" + next, middle = "[Two\n" + next;
    const auto rolling = speaker::window(line, next, both, false);
    const auto shifted = speaker::window(line, middle, middle, false);
    const auto stable = speaker::window(line, next, next, false);
    assert(rolling.nativeRows && rolling.creditRows == 5 && rolling.body.empty());
    assert(shifted.nativeRows && shifted.creditRows == 2);
    assert(!stable.nativeRows && stable.body == " Three\n[Four");
    assert(!speaker::window(line, next, "[B: One\n" + next, false));
    assert(!speaker::window(line, next, "", false));
    // Both editions can append a credit without a '[' prefix. The new
    // message starts exactly on the second row in the display buffer.
    for (bool rtl : {false, true}) {
        const std::string credit = rtl ? "\xe4\x51\x81\x46" : "\x83\x72\x81\x75";
        const std::string incoming = credit + "Two\nThree";
        const auto shared = speaker::window(line, incoming, credit + "One\n" + incoming, rtl);
        assert(shared && shared.rtl == rtl && shared.creditRows == 3 && shared.nativeRows);
        assert(!speaker::window(line, incoming, "B: One\n" + incoming, rtl));
        const auto mixed = speaker::window(line, incoming, "* One\n" + incoming, rtl);
        assert(!mixed && mixed.nativeRows && mixed.rtl == rtl);
        assert(!speaker::window(line, incoming, "Unknown", rtl));
    }
    const std::string time = "[Two\n[12:30";
    assert(!speaker::window(line, time, time, false));
    const std::string full = "[Two\n[\x82\x60\x81\x46 Three";
    assert(speaker::window(line, full, full, false).creditRows == 2);
    line.anonymous = true;
    assert(!speaker::window(line, next, both, false));
    journey::speakerBox = true;
    for (auto header : {rolling, shifted}) {
        speaker::publish(header);
        for (float sx : {1.f, .75f}) {
            Ui ui;
            ui.dialogueCells['A'] = {0, 16.f};
            for (float scroll : {0.f, 7.f, 15.f, 22.f}) {
                float y = 308;
                uint32_t rec[28]{};
                assert(ui.windowTop(rec, (uint64_t(308) << 32) | (uint64_t(431) << 48), 0, 448 * sx, y, 324));
                for (int shadow : {0, 2}) {
                    ps2::gs::Vertex v{};
                    v.r = shadow ? 40 : 128;
                    unsigned names = 0;
                    float last = 0;
                    for (unsigned row = 0; row < 3; ++row) {
                        float x = 256 - (222 - shadow) * sx;
                        auto draw = [&](unsigned code) {
                            journey::Letter c{x, 319 + 30.f * row + shadow - scroll, 16 * sx, 23, 0};
                            x += 16 * sx;
                            assert(ui.credit(v, ui.drawSerial, uint64_t(316) << 32, code, c));
                            return c;
                        };
                        if (header.creditRows & (1u << row)) {
                            auto name = draw('A');
                            if (!names++) assert(name.name && name.tabY == 319 + shadow - rim::name_rise + 1.5f);
                            else assert(!name.tabW);
                            assert(!draw(':').tabW);
                        }
                        auto first = draw('X'), second = draw('Y');
                        assert(first.logical == ~0u && second.logical == ~0u);
                        assert(first.tabX == 256 - (222 - shadow) * sx && second.tabX == first.tabX + first.tabW);
                        assert(first.tabY == first.y + rim::body_drop && (!row || first.tabY == last + 30));
                        last = first.tabY;
                    }
                }
            }
        }
    }
    speaker::publish({});
    journey::speakerBox = false;
}

static void namedRows() {
    bianca::Line line{};
    line.key.source = bianca::Source::scenario;
    line.speaker = {bianca::Attribution::label, "A", {}, {}};
    const std::string glyph = "\x82\xa0", wrap = "\n\x81\x40\x81\x40";
    auto identify = [&](const std::string &body) {
        return speaker::identify(line, "A\x81\x75" + body, false);
    };
    const auto shortLine = identify(glyph + wrap + glyph + wrap + glyph);
    using namespace typography;
    const TextStyle style{Script::japanese, hd, 448, 30};
    auto layout = [&](const speaker::Header &header, float advance = 21) {
        auto run = TextDecoder::page(header.body, style.script, [&](auto) { return FontMetrics{advance}; });
        return ParagraphLayout::compose(run, style, true);
    };
    assert(layout(shortLine).lines == 2);
    assert(layout(identify(glyph + wrap + glyph)).lines == 2);
    assert(layout(identify(glyph + "\n" + glyph + wrap + glyph)).lines == 3);
    assert(layout(identify(glyph + wrap + "\x81\x40" + glyph + wrap + glyph)).lines == 3);
    auto full = identify(glyph + "\x81\x42" + wrap + glyph + wrap + glyph);
    assert(layout(full).lines == 3);
    std::string longLine;
    for (int i = 0; i < 18; ++i) longLine += glyph;
    auto wideLine = identify(glyph + wrap + longLine + wrap + glyph);
    assert(layout(wideLine, 24).lines == 3 && layout(wideLine, 18).lines == 2);

    journey::speakerBox = true;
    for (bool wide : {false, true}) {
        const float sx = wide ? .75f : 1.f;
        for (auto header : {shortLine, full}) {
            speaker::publish(header);
            Ui ui;
            ui.japanese = true;
            ui.dialogueCells['A'] = {0, 21.f};
            ui.dialogueCells[0x82a0] = {0, 21.f};
            ui.dialogueCells[0x8142] = {0, 21.f};
            float top = 308;
            uint32_t rec[28]{};
            assert(ui.windowTop(rec, uint64_t(308) << 32 | uint64_t(431) << 48, 0, 448 * sx, top, 324));
            for (bool shadow : {false, true}) {
                ps2::gs::Vertex v{};
                v.r = v.g = v.b = shadow ? 32 : 128;
                const float start = 256 - (shadow ? 222 : 224) * sx;
                auto draw = [&](unsigned code, float dx, int row) {
                    journey::Letter c{start + dx * sx, 318.f + 30 * row + (shadow ? 2 : 0), 19 * sx, 23, 0};
                    assert(ui.credit(v, ui.drawSerial, uint64_t(316) << 32, code, c));
                    return c;
                };
                auto name = draw('A', 0, 0);
                assert(!draw(0x8175, 21, 0).tabW);
                auto first = draw(0x82a0, 32, 0);
                if (header.body == full.body) draw(0x8142, 52, 0);
                auto second = draw(0x82a0, 28, 1);
                auto third = draw(0x82a0, 28, 2);
                assert(first.tabY - (name.tabY + name.tabH) >= 12);
                assert(first.tabX == start && third.tabX == start);
                assert(third.tabY + third.tabH < 432 - rim::depth);
                if (header.body == shortLine.body) {
                    assert(second.tabX > first.tabX && second.tabY == first.tabY);
                    assert(third.tabY == first.tabY + 30);
                } else {
                    assert(second.tabX == start && second.tabY == first.tabY + 30);
                    assert(third.tabY == first.tabY + 60);
                }
                // The original inline positions remain available to the history viewer.
                assert(second.x == start + 28 * sx && third.y == first.y + 60);
            }
        }
    }
    speaker::publish({});
    journey::speakerBox = false;
}

int main() {
    nameBox();
    namedRows();
    scrollingRows();
    fontSwitch();
    reveal();
    englishDialogue(false);
    englishDialogue(true);
    bitmapSize(false);
    bitmapSize(true);
    translatedChoices(false);
    translatedChoices(true);
    enemyPlate(false);
    enemyPlate(true);
    for (bool wide : {false, true}) {
        for (bool shadow : {false, true}) {
            italianText(wide, shadow);
            tacticsMenu(wide, shadow);
            japaneseMessage(wide, shadow);
            partyGrid(wide, shadow);
            battleLine(wide, shadow);
            compactWisdom(wide, shadow);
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
