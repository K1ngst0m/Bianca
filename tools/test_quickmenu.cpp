// Build against the patched host. No disc, window or physical controller required.
// c++ -std=c++20 -I "$host" tools/test_quickmenu.cpp "$host/quickmenu.cpp" -o test_quickmenu
#include "quickmenu.hpp"
#include "stick_map.hpp"
#include <cassert>
#include <tuple>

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
    quickmenu::Menu menu;
    quickmenu::Picture picture;
    quickmenu::Values v;
    v.language = "Language: < Chinese >  Playing";
    v.crt = "CRT-Guest-Advanced";
    auto bounds = [&] {
        menu.draw(w, h, v, picture);
        return std::tuple(picture.x, picture.y, picture.width, picture.height);
    };
    for (const auto hint : {"Enter/A: set next start (separate card)   Esc: cancel",
                            "Use Last used in Game Settings to enable F1.",
                            "Game Settings > Change > Set Up with this disc"}) {
        v.language_hint = hint;
        menu.open();
        auto expected = bounds();
        for (int n = 0; n < 18; ++n) {
            if (menu.side() == quickmenu::Command::language) break;
            menu.move(1);
        }
        assert(menu.side() == quickmenu::Command::language);
        assert(bounds() == expected);
        menu.move(1);
        assert(menu.side() == quickmenu::Command::scale);
        // Live scale changes must redraw the row without resizing the panel.
        // Changing just the next-start setting must leave the label alone.
        v.scale_now = v.scale_next = 1;
        assert(bounds() == expected);
        auto previous = picture.rgba;
        for (int scale : {2, 3, 4, 1}) {
            v.scale_next = scale;
            assert(bounds() == expected && previous == picture.rgba);
            v.scale_now = scale;
            assert(bounds() == expected && previous != picture.rgba);
            previous = picture.rgba;
        }
        menu.move(3);
        assert(menu.side() == quickmenu::Command::widescreen);
        menu.move(1);
        assert(menu.side() == quickmenu::Command::ui_layout);
        assert(menu.choose() == quickmenu::Command::ui_layout);
        assert(bounds() == expected);
        previous = picture.rgba;
        v.wide_ui = !v.wide_ui;
        assert(bounds() == expected && previous != picture.rgba);
        menu.close();
    }
}

int main() {
    resume_controls();
    panel_bounds(1280, 800);
    panel_bounds(1920, 1080);
}
