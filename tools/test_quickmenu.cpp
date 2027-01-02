// Build against the patched host. No disc, window or physical controller required.
// c++ -std=c++20 -I "$host" -I "$host/../runtime/include" tools/test_quickmenu.cpp "$host/quickmenu.cpp" -o
// test_quickmenu
#include "quickmenu.hpp"
#include "stick_map.hpp"
#include "../pc/title.hpp"
#include "../pc/journal_ui.hpp"
#include "../pc/music.hpp"
#include <cassert>
#include <tuple>

static void field_controls() {
    constexpr std::uint16_t confirm = 0x2000, triangle = 0x1000, cancel = 0x4000;
    controls::Interaction input;
    auto poll = [&](std::uint16_t held, bool field) { return input.map(held, field, confirm, triangle); };
    assert(!controls::invertX && !controls::quickAction);
    assert(!journey::itemIcons && !journey::battlePortraits && !journey::portraitFrame);
    // Both choices of the south/east confirm button, including a held
    // input across a transition to a dialogue, menu or battle.
    for (auto action : {confirm, cancel}) {
        controls::Interaction pad;
        auto other = action == confirm ? cancel : confirm;
        assert(pad.map(action, true, action, triangle) == triangle);
        assert(pad.map(action, false, action, triangle) == 0);
        assert(pad.map(0, false, action, triangle) == 0);
        assert(pad.map(action, false, action, triangle) == action);
        assert(pad.map(other, true, action, triangle) == other);
        assert(pad.map(triangle, true, action, triangle) == action);
    }
    assert(poll(confirm, true) == triangle);
    assert(poll(confirm, false) == 0);
    assert(poll(confirm | cancel, false) == cancel);
    assert(poll(0, false) == 0);
    assert(poll(confirm, false) == confirm);
    assert(poll(confirm, true) == 0);
    assert(poll(triangle, true) == confirm);
    assert(poll(triangle, false) == 0);
    assert(poll(0, false) == 0);
    assert(poll(triangle, false) == triangle);
    assert(poll(0, true) == 0);
    assert(poll(confirm | triangle, true) == (confirm | triangle));
    for (int raw : {-32768, -18000, 0, 18000, 32767}) {
        std::uint8_t x, y, rx, ry;
        stick_map::to_bytes(controls::horizontal(raw, false), 0, x, y);
        stick_map::to_bytes(controls::horizontal(raw, true), 0, rx, ry);
        assert(y == 128 && ry == y);
        if (raw == 0) assert(x == 128 && rx == 128);
        else assert(raw > 0 ? x > 128 && rx < 128 : x < 128 && rx > 128);
        if (raw == -32768) assert(x == 0 && rx == 255);
    }
}

static void resume_controls() {
    // Steam virtual Xbox pad at rest. No axis is exactly centered.
    std::uint8_t lx, ly, rx, ry;
    stick_map::to_bytes(999, 484, lx, ly);
    stick_map::to_bytes(243, 746, rx, ry);
    assert(lx == 132 && ly == 130 && rx == 129 && ry == 131);

    stick_map::ResumeInput input;
    constexpr std::uint16_t start = 8, right = 32, circle = 0x2000, cross = 0x4000;
    auto poll = [&](std::uint16_t buttons) {
        input.filter(buttons, lx, ly, rx, ry);
        return buttons;
    };
    for (auto close : {start, cross}) {
        input.suspend();
        assert(poll(close) == 0);
        assert(poll(close | right) == right);
        assert(poll(circle) == circle);
        assert(poll(close) == close);
        assert(lx == 132 && ly == 130 && rx == 129 && ry == 131);
    }

    // A stick held through resume must not move the character, gate a
    // button or block the other stick. Re-center, then check full travel.
    input.suspend();
    for (int i = 0; i < 20; ++i) {
        stick_map::to_bytes(27000, 0, lx, ly);
        assert(poll(i ? circle : start) == (i ? circle : 0));
        assert(lx == 128 && ly == 128 && rx == 129 && ry == 131);
    }
    stick_map::to_bytes(999, 484, lx, ly);
    assert(poll(0) == 0 && lx == 132 && ly == 130);
    for (int x = 0; x <= 255; ++x) {
        lx = x;
        assert(poll(0) == 0 && lx == x);
    }
}

static void panel_bounds(int w, int h) {
    using C = quickmenu::Command;
    using S = quickmenu::Values::LanguageState;
    quickmenu::Menu menu;
    quickmenu::Picture picture;
    quickmenu::Values v;
    v.language = "Chinese";
    v.crt = "CRT-Guest-Advanced";
    v.at_title = true;
    auto bounds = [&] {
        menu.draw(w, h, v, picture);
        assert(picture.x >= 0 && picture.x + picture.width <= w);
        assert(picture.y >= 0 && picture.y + picture.height <= h);
        return std::tuple(picture.x, picture.y, picture.width, picture.height);
    };
    menu.open(true);
    auto expected = bounds();
    // A live settings cursor must leave exactly the same pixels as a full draw.
    auto &font = books::commands;
    for (int direction : {1, -1}) {
        menu.move(direction);
        v.ticks += 16;
        assert(bounds() == expected);
        for (unsigned dt : {16, 16, 24, 24, 170, 500}) {
            v.ticks += dt;
            assert(font.sword.height > 0);
            font.sword.paint(font.window(picture, false), font.cursor, v.ticks);
            auto partial = picture.rgba;
            assert(bounds() == expected && picture.rgba == partial);
        }
    }
    assert(menu.choose() == C::none);
    for (C cmd : {C::look, C::crt, C::scale, C::textures, C::sharp_2d, C::overscan, C::camera_zoom, C::widescreen,
                  C::ui_layout, C::fullscreen, C::screen_mode, C::fps, C::portraits, C::font_style, C::font_size, C::speaker_box, C::item_icons,
                  C::battle_portraits, C::portrait_frame}) {
        assert(menu.side() == cmd && menu.choose() == cmd);
        assert(bounds() == expected);
        if (cmd == C::camera_zoom) {
            assert(!journey::cameraZoom);
            auto off = picture.rgba;
            for (int percent = journey::zoomStep; percent <= journey::zoomMax; percent += journey::zoomStep) {
                journey::cameraZoom = journey::nextZoom(journey::cameraZoom, 1);
                assert(journey::cameraZoom == percent);
                assert(bounds() == expected && off != picture.rgba);
            }
            assert(journey::nextZoom(0, -1) == -journey::zoomStep);
            assert(journey::nextZoom(journey::zoomMin, -1) == journey::zoomMax);
            for (int percent = journey::zoomMin; percent < 0; percent += journey::zoomStep) {
                journey::cameraZoom = journey::nextZoom(journey::cameraZoom, 1);
                assert(journey::cameraZoom == percent);
                assert(bounds() == expected && off != picture.rgba);
            }
            journey::cameraZoom = journey::nextZoom(journey::cameraZoom, 1);
            assert(!journey::cameraZoom && bounds() == expected && off == picture.rgba);
        }
        if (cmd == C::scale) {
            auto previous = picture.rgba;
            for (int scale : {2, 3, 4, 1}) {
                v.scale_next = scale;
                assert(bounds() == expected && previous == picture.rgba);
                v.scale_now = scale;
                assert(bounds() == expected && previous != picture.rgba);
                previous = picture.rgba;
            }
        }
        if (cmd == C::ui_layout) {
            auto previous = picture.rgba;
            v.wide_ui = false;
            assert(bounds() == expected && previous != picture.rgba);
        }
        if (cmd == C::item_icons || cmd == C::battle_portraits || cmd == C::portrait_frame) {
            auto &option = cmd == C::item_icons ? journey::itemIcons
                           : cmd == C::battle_portraits ? journey::battlePortraits : journey::portraitFrame;
            auto off = picture.rgba;
            option = true;
            assert(bounds() == expected && off != picture.rgba && !journey::portraits);
            option = false;
            assert(bounds() == expected && off == picture.rgba);
        }
        if (cmd == C::portraits) {
            assert(!journey::portraits);
            auto off = picture.rgba;
            journey::portraits = true;
            assert(bounds() == expected && off != picture.rgba);
            journey::portraits = false;
            assert(bounds() == expected && off == picture.rgba);
        }
        if (cmd == C::speaker_box) {
            assert(!journey::speakerBox);
            auto off = picture.rgba;
            journey::speakerBox = true;
            assert(bounds() == expected && off != picture.rgba);
            assert(!journey::portraits && typography::style == typography::hd);
            journey::speakerBox = false;
            assert(bounds() == expected && off == picture.rgba);
        }
        if (cmd == C::font_size) {
            using Size = typography::FontSize;
            auto saved = picture.rgba;
            for (int i : {0, 2, 3, Size::normal}) {
                Size::index = i;
                assert(bounds() == expected && (saved == picture.rgba) == (i == Size::normal));
                assert(typography::style == typography::hd && !journey::speakerBox);
            }
        }
        if (cmd == C::font_style) {
            auto hd = picture.rgba;
            typography::style = typography::ds;
            assert(bounds() == expected && hd != picture.rgba);
            assert(font.measure(books::labels::ascii, "99999999 MP") > 0);
            typography::style = typography::hd;
            assert(bounds() == expected && hd == picture.rgba);
        }
        menu.move(1);
    }
    assert(menu.back());
    menu.move(1);
    menu.choose();
    assert(menu.side() == C::language && menu.choose() == C::set_language);
    for (auto state : {S::locked, S::missing, S::current, S::saved, S::importable, S::failed}) {
        v.language_state = state;
        assert(bounds() == expected);
    }
    v.key_rows.resize(26, {"L3", "Shift"});
    menu.move(1);
    for (bool edit : {false, true}) {
        assert(menu.choose() == C::change_keys && menu.on_keys_page());
        assert(bounds() == expected);
        assert(menu.choose() == (edit ? C::key_edit : C::none));
        assert(menu.capturing() == edit);
        menu.stop_capture();
        menu.move(25);
        assert(bounds() == expected && menu.key_row() == 25);
        if (edit) {
            menu.move(1);
            assert(menu.choose() == C::none);
            assert(menu.choose() == C::key_defaults);
        }
        assert(menu.back());
        menu.move(1);
    }
    assert(menu.side() == C::none && menu.choose() == C::confirm_button);
    assert(bounds() == expected);
    for (auto cmd : {C::translation, C::invert_x, C::quick_action}) {
        menu.move(1);
        assert(menu.side() == cmd && menu.choose() == cmd);
        assert(bounds() == expected);
    }
    menu.move(1);
    assert(menu.side() == C::none && menu.choose() == C::zoom_controls);
    assert(bounds() == expected);
    assert(menu.back());
    menu.move(1);
    menu.choose();
    for (auto cmd : {C::exp, C::gold, C::speed, C::encounters, C::drops, C::recruits, C::reveal, C::auto_save}) {
        assert(menu.side() == cmd);
        menu.move(1);
    }
    assert(menu.back());
    menu.move(1);
    menu.choose();
    for (auto cmd : {C::sound, C::music, C::effects, C::text_speed}) {
        assert(menu.side() == cmd && menu.choose() == cmd);
        menu.move(1);
    }
    assert(menu.back());
    menu.move(1);
    assert(menu.choose() == C::resume);
    menu.open();
    assert(menu.choose() == C::resume);
    menu.move(1);
    assert(menu.choose() == C::save);
    menu.move(1);
    assert(menu.choose() == C::load);
    menu.move(-4);
    assert(menu.choose() == C::none && menu.quit_armed());
    menu.move(-1);
    assert(!menu.quit_armed());
    menu.move(1);
    assert(menu.choose() == C::none && menu.choose() == C::title);
    menu.move(1);
    assert(menu.choose() == C::none && menu.choose() == C::quit);
    for (bool wide : {false, true}) {
        for (bool retro : {false, true}) {
            v.wide_ui = true;
            v.widescreen = wide;
            v.retro = retro;
            menu.open(true);
            bounds();
            books::Commands title;
            title.loaded = true;
            books::display = books::View{books::home, books::settings, 1, 2, 0}.pack();
            quickmenu::Picture home;
            title.draw(w, h, home, wide, 0, retro);
            assert(home.x == picture.x && home.y == picture.y);
            // The same four rows, padding and split must land on the same pixels.
            int x = title.left + title.width / 2;
            for (int i = 0; i < 5; ++i) {
                int y = title.rowY(i);
                assert(menu.select_at(x, y));
                assert(menu.select_at(x, y + title.step - 1));
            }
            assert(!menu.select_at(x, title.rowY(4) - title.gap / 2));
            assert(menu.select_at(x, title.rowY(2) + title.step / 2));
            menu.choose();
            assert(menu.side() == C::exp);
            bounds();
            assert(menu.select_at(w / 2, title.rowY(1) + title.step / 2));
            assert(menu.side() == C::gold);
            assert(!menu.select_at(0, 0));
            books::display = 0;
        }
    }
}

// At each boost the guest generates several batches for every batch consumed.
// Check the exact sequence and phase, not just its pitch or average loudness.
static void music_clock() {
    music::Stream stream;
    constexpr int volume[4] = {16384, 0, 0, 16384};
    for (int speed = 1; speed <= 8; ++speed) {
        stream.begin();
        int phase = 0;
        for (int n = 0; n < 64; ++n) {
            for (int k = 0; k < speed; ++k) {
                int16_t l[32], r[32];
                for (int i = 0; i < 32; ++i) {
                    l[i] = 2 * (++phase % 10000);
                    r[i] = -l[i];
                }
                stream.feed(l, r, 32, volume);
            }
            int16_t mix[64] = {};
            stream.paused = true;
            stream.mix(mix, 32);
            assert(mix[0] == 0 && mix[63] == 0);
            stream.paused = false;
            stream.mix(mix, 32);
            if (n > 32)
                for (int i = 0; i < 32; ++i) {
                    assert(std::abs(mix[2 * i] - (32 * n + i + 1)) <= 1);
                    assert(mix[2 * i + 1] == -mix[2 * i]);
                }
        }
        stream.reset();
        int16_t tail[64]{};
        stream.mix(tail, 32);
        for (auto i : tail)
            assert(!i);
    }
}

// No font bank is required. The same geometry is used for every language.
static void adventure_books(int w, int h, bool wide) {
    using namespace books;
    static_assert(Layout::x16(16 * 16) == Layout::split * 16);
    static_assert(Layout::x16(496 * 16) == Layout::end * 16);
    static_assert(Layout::left + Layout::width < Layout::split);
    static_assert(Layout::rowCenter(6) < Layout::top + 200);
    Commands c;
    c.loaded = true;
    quickmenu::Picture frame;
    auto draw = [&](View v, unsigned ticks) {
        display = v.pack();
        assert(view().pack() == v.pack());
        c.draw(w, h, frame, wide, ticks);
        assert(frame.x >= 0 && frame.y >= 0 && frame.x + frame.width <= w && frame.y + frame.height <= h);
    };
    const View title{home, books::select, 42, 0, 0};
    draw(title, 250);
    const auto first = frame.rgba;
    const int x = c.left + c.width / 2;
    for (int i = 0; i < 6; ++i)
        assert(c.hit(x, c.rowY(i) + c.step / 2) == unsigned(i + 1));
    assert(!c.hit(x, c.rowY(4) - c.gap / 2));
    assert(!c.hit(c.left - 1, c.top));
    assert(!selectable(create, title));
    assert(!selectable(resume, {home, create, 0, 1, 0}));
    hasSession = true;
    assert(selectable(resume, {home, create, 0, 1, 0}));
    assert(!selectable(books::select, {home, create, 0, 1, 0}));
    hasSession = false;
    draw({home, create, 1, 2, 0, 0, 2}, 450);
    assert(view().story() && !view().journal());
    assert(!c.hit(x, c.rowY(create)));
    assert(selectable(0, view()) && selectable(1, view()) && !selectable(2, view()));
    const int pick = c.storyX() + c.width / 2;
    assert(c.hit(pick, c.rowY(create) - 1) == 0);
    assert(c.hit(pick, c.rowY(create)) == 1);
    assert(c.hit(pick, c.rowY(create) + c.step) == 2);
    assert(c.hit(pick, c.rowY(create) + 2 * c.step) == 0);
    const auto extras = frame.rgba;
    draw({home, create, 1, 2, 0, 0, 1}, 650);
    assert(frame.rgba != extras);
    draw(title, 750);
    assert(first != frame.rgba);
    auto origin = std::make_pair(c.left, c.top);
    draw({list, books::select, 42, 0, 1, 7}, 750);
    assert(view().parent() && view().journal());
    assert(std::make_pair(c.left, c.top) == origin);
    auto last = frame.rgba;
    // The 222 active lines of Retro occupy 222/240 of the output.
    c.draw(w, h, frame, wide, 750, true);
    assert(c.left > origin.first && c.top > origin.second);
    assert(c.hit(c.left + c.width / 2, c.rowY(5) + c.step / 2) == 6);
    draw({list, books::select, 42, 0, 1, 1}, 750);
    assert(last != frame.rgba);
    draw({list, manage, 42, 0, 8, 7, 2}, 750);
    assert(view().row == 7 && view().choice == 2);
    draw({list, resume, 42, 0, 12}, 750);
    assert(!view().parent() && !view().journal());
    display = 0;
}

static void button_panel(bool wide, int w, int h) {
    quickmenu::Picture frame;
    for (bool retro : {false, true}) {
        books::Grid grid(w, h, wide, retro);
        for (bool ps : {false, true}) {
            confirm::ps = ps;
            confirm::picker.begin(0);
            books::commands.chooseButton(grid, frame);
            assert(frame.x >= 0 && frame.y >= 0 && frame.x + frame.width <= w && frame.y + frame.height <= h);
            const auto start = frame.rgba;
            confirm::picker.press(confirm::bottom, true);
            books::commands.chooseButton(grid, frame);
            assert(start != frame.rgba);
            confirm::picker.close();
        }
    }
}

// Inspect straight RGBA, not a screenshot on black. Opaque black and a
// half-transparent fill look identical at the title screen.
static void field_windows(int w, int h, bool wide, bool retro) {
    books::Grid grid(w, h, wide, retro);
    quickmenu::Picture out;
    auto pixel = [&](int x, int y) {
        assert(x >= out.x && y >= out.y && x < out.x + out.width && y < out.y + out.height);
        return out.rgba[(y - out.y) * out.width + x - out.x];
    };
    books::display = 0;
    journey::Browser b;
    const int middle = w / 2;
    const int split = grid.x(books::Layout::split);
    const int hint = grid.y(355) + grid.step / 2;
    const int edge = grid.messageLeft + grid.px(15);
    assert(grid.messageLeft == grid.x(wide ? 76 : 32));
    assert(grid.messageLeft + grid.messageWidth == grid.x(wide ? 436 : 480));
    for (auto panel : {journey::Panel::write, journey::Panel::read}) {
        b.panel = panel;
        b.count = panel == journey::Panel::write ? journey::manual : journey::slots;
        b.records[0].data.time = 1000;
        b.records[0].photo = {{0x335577}, 1, 1, true};
        b.draw(grid, out, 0);
        assert(pixel(grid.left + grid.px(15), grid.top + grid.step / 2) == 0x80000000u);
        assert(pixel(grid.left + grid.px(15), b.top + grid.step * 2) == 0x80000000u);
        assert(pixel(split + grid.px(16), grid.top + grid.step) == 0x80000000u);
        assert(pixel(edge, hint) == 0x80000000u);
        if (wide)
            assert(pixel(grid.left + grid.px(15), hint) == 0);
        assert(pixel((split + grid.x(books::Layout::end)) / 2, grid.top + grid.step * 3) == 0xff335577u);
        assert(pixel(middle, grid.y(325)) == 0);
    }
    b.panel = journey::Panel::history;
    b.count = 1;
    b.log.push_back({{}, 512, 127, wide, {{wide ? 88.f : 30.f, 320, 15, 20, 0}}});
    journey::masks.resize(1);
    const int pageY = grid.y(wide ? 370 : 210);
    if (wide) {
        auto glyphs = b.log.front();
        // A scanline capture may have unrelated scenery on either side.
        b.log.front() = {journey::Pixels(512, 0x112233), 512, 1, true};
        b.draw(grid, out, 0);
        assert(pixel(middle, pageY) == 0xff112233u);
        assert(pixel(grid.x(72), pageY) == 0 && pixel(grid.x(440), pageY) == 0);
        b.log.front() = glyphs;
        journey::talking = true;
        b.draw(grid, out, 0);
        const int previous = grid.y(215);
        assert(pixel(middle, previous) == 0x80000000u);
        assert(pixel(middle, pageY) == 0x80000000u); // dim the live text only
        // Sample the upper padding. Long translated hints cross the middle of this window.
        assert(pixel(grid.x(460), grid.top) == 0x80000000u);
        journey::livePage = b.log.front().pageId = 7;
        b.draw(grid, out, 0);
        assert(!pixel(middle, previous) && !pixel(middle, pageY));
        journey::livePage = 0;
        journey::talking = false;
    }
    b.draw(grid, out, 0);
    assert(pixel(middle, pageY) == 0x80000000u);
    const int footer = grid.y(wide ? 249 : 352) + grid.step / 2;
    assert(pixel(edge, footer) == (wide ? 0x80000000u : 0xf0000000u));
    auto footerInk = books::commands.window(out, true);
    footerInk.backing = 240;
    footerInk.letter(edge, footer, 255, 255, 1);
    assert(pixel(edge + 1, footer + 1) == 0xff000000u);
    b.draw(grid, out, 0, books::labels::loadReady);
    assert(pixel(edge, grid.y(366) + grid.step / 2) == 0x80000000u);
    auto ink = books::commands.window(out, true);
    const int y = grid.y(366) + grid.step / 2;
    const int x = edge;
    ink.letter(x, y, 255, 128, 2);
    assert(pixel(x, y) == 0xc0aaaaaau);
    ink.letter(x, y, 255, 255, 2);
    assert(pixel(x, y) == 0xffffffffu);
    books::commands.hyllian = true;
    b.draw(grid, out, 0, books::labels::loadReady);
    assert(pixel(x, y) == 0x88000000u);
    books::commands.hyllian = false;
}

static void management_catalog() {
    using namespace desk;
    unsetenv("BIANCA_DESK");
    assert(!Catalog{}.enabled);
    setenv("BIANCA_DESK",
           "3 101 book|ja / DS\n6 102 * summer|v1\n9 103 |\n10 104 |\n11 105 |\n"
           "99 106 invalid|bad\n3 99 low|bad\n4 241 high|bad\n", 1);
    Catalog catalog;
    assert(catalog.enabled && catalog.pages[0].size() == 10);
    assert(catalog.pages[0][backup].code == 91 && catalog.pages[0][send].code == 92);
    assert(catalog.pages[restore].size() == 2 && catalog.pages[restore][0].detail == "ja / DS");
    assert(catalog.pages[receive].size() == 1);
    assert(catalog.pages[model][0].name == "* summer");
    assert(catalog.pages[desk::access].size() == 4);
    for (auto &page : catalog.pages)
        assert(page.back().kind == back);
    auto view = books::View::from(books::View{books::home, books::manage, 0, 1, 208, 3, 1}.pack());
    assert(view.manager() && !view.story() && view.row == 3 && view.choice == 1);
    unsetenv("BIANCA_DESK");
}

static void name_contour() {
    quickmenu::Picture out{};
    out.width = 900;
    out.height = 300;
    for (bool rtl : {false, true}) {
        out.rgba.assign(out.width * out.height, 0);
        auto ink = books::commands.window(out, true);
        ink.frame(0, 66, out.width, out.height - 66, 1.5f, false, 190, 66, rtl);
        auto at = [&](int x, int y) { return out.rgba[y * out.width + (rtl ? out.width - 1 - x : x)]; };
        assert(!at(450, 32) && !at(0, 0) && !at(0, 66));
        auto over = [&](int j, int background) {
            const auto pixel = at(130, j);
            const int alpha = pixel >> 24;
            return (int(pixel & 255) * alpha + background * (255 - alpha) + 127) / 255;
        };
        int peak = 0, bright = 0, half = 0;
        for (int j = 0; j < 24; ++j) {
            assert(at(450, 66 + j) == at(130, j));
            peak = std::max(peak, over(j, 0));
            bright = std::max(bright, over(j, 180));
            assert(at(130, 66 + j) == at(450, 130)); // No seam through the tab.
        }
        assert(bright >= 184 && bright <= 193);
        for (int j = 0; j < 24; ++j)
            half += over(j, 0) * 2 >= peak;
        assert(peak >= 165 && peak <= 174 && half >= 10 && half <= 12);
    }
}

static void live_zoom() {
    journey::setCameraZoom(15);
    journey::tickZoom();
    journey::zoomAxis = -1;
    for (int i = 0; i < 30; ++i) journey::tickZoom();
    assert(journey::liveZoom == -15);
    journey::zoomAxis = 0;
    for (int i = 0; i < 600; ++i) journey::tickZoom();
    assert(journey::liveZoom == -15);
    journey::zoomRequest = journey::LensRequest::reset;
    for (int i = 0; i < 15; ++i) journey::tickZoom();
    assert(journey::liveZoom == 15);
    journey::setCameraZoom(0);
    journey::tickZoom();
    journey::LiveZoom z;
    auto hold = [&](int hz, float axis) {
        for (int i = 0; i < hz; ++i) z.advance(1.f / hz, axis, 0, false, 0);
    };
    for (int hz : {30, 60, 144, 240}) {
        z = {};
        hold(hz, -.5f);
        assert(std::abs(z.value + 30.f) < .001f);
        const float near = z.value;
        for (int i = 0; i < 10; ++i) hold(hz, 0);
        assert(z.value == near);
        hold(hz, -1);
        assert(z.value == journey::zoomMin);
        for (int i = 0; i < 3; ++i) hold(hz, 1);
        assert(z.value == journey::zoomMax);
        z.advance(.01f, 0, 0, true, 15);
        hold(hz, 0);
        assert(z.value == 15);
        z.advance(.01f, 0, 1, false, 15);
        assert(z.value < 15 && z.value > 10);
        hold(hz, 0);
        assert(z.value == 10);
    }
}

int main() {
    live_zoom();
    field_controls();
    name_contour();
    management_catalog();
    books::Cursor cursor;
    assert(cursor.move(0, 100, 40, 0) == 100);
    assert(cursor.move(0, 140, 40, 16) == 100);
    assert(cursor.move(0, 140, 40, 32) > 100 && cursor.at(32) < 140);
    assert(cursor.move(0, 140, 40, 88) == 140);
    assert(cursor.move(1, 120, 40, 96) == 120);
    assert(cursor.move(1, 280, 40, 112) == 280);
    for (bool wide : {false, true}) {
        field_windows(1920, 1080, wide, false);
        field_windows(1280, 800, wide, true);
        button_panel(wide, 1280, 800);
        button_panel(wide, 640, 480);
        adventure_books(1280, 800, wide);
        adventure_books(1920, 1080, wide);
        adventure_books(640, 480, wide);
    }
    music_clock();
    panel_bounds(640, 480);
    resume_controls();
    panel_bounds(1280, 800);
    panel_bounds(1920, 1080);
}
