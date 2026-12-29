#pragma once

static std::atomic<bool> wide_ui{true};
bool dq5_ui_wide() {
    return wide_ui.load(std::memory_order_relaxed);
}
void dq5_set_ui_wide(bool value) {
    wide_ui.store(value, std::memory_order_relaxed);
}

#ifndef BIANCA_HEADLESS
// Window depths depend on party size and on the number of menus underneath.
// Identify DQ5's shared fill, frame/cursor and glyph textures instead of
// selecting a few window slots. Fades and battle effects use other packets.
static bool dq5_window(const State &s) {
    const auto z = s.queue[0].z;
    if (z < 0xffff00 || z > 0xffffbd || s.queue[1].z != z)
        return false;
    const auto tex = s.ctx[0].tex0;
    const auto page = tex & 0x3fffu;
    const auto format = (tex >> 20) & 63u;
    const auto size = (tex >> 26) & 255u;
    return (page == 0x3f48 && format == PSMT8 && size == 0x57) ||
           (page == 0x3f38 && format == PSMT4 && size == 0x67) ||
           (page == 0x3f6c && format == PSMT4 && size == 0x55);
}

// DQ5 draws a horizontally wrapping 512x128 layer above the world map.
// It uses a full-width fan, bypassing the camera projection. Require both
// original endpoints and the texture format before adjusting the U span.
static bool world_strip(const State &s) {
    const auto &ctx = s.ctx[0];
    if ((ctx.clamp & 15u) || ((ctx.tex0 >> 20) & 63u) != PSMT8 || ((ctx.tex0 >> 26) & 255u) != 0x79u)
        return false;
    const unsigned left = ctx.xyoffset & 65535u;
    const unsigned top = (ctx.xyoffset >> 32) & 65535u;
    unsigned lo = ~0u, hi = 0;
    for (int i = 0; i < 3; ++i) {
        const auto &v = s.queue[i];
        if (v.z != 1 || (v.x != left && v.x != left + 512 * 16) || (v.y != top && v.y != top + 128 * 16))
            return false;
        if (v.x == left)
            lo = v.u;
        else
            hi = v.u;
    }
    return hi >= lo && hi - lo == 511 * 16;
}

// DQ5 draws into a 512-pixel framebuffer. Vertices have a GS origin and
// four fractional bits. Scissors are inclusive framebuffer pixels.
struct Dq5LayoutRect {
    static constexpr int canvas = 512;
    int left, width;
    constexpr int x16(int x) const { return left * 16 + x * width / canvas; }
};

static constexpr Dq5LayoutRect dq5_layout_rect(bool wide) {
    constexpr int canvas = Dq5LayoutRect::canvas;
    const int width = wide ? canvas * 3 / 4 : canvas;
    return {(canvas - width) / 2, width};
}
static_assert(dq5_layout_rect(true).x16(16 * 16) == books::Layout::messageInset * 16);
static_assert(dq5_layout_rect(true).x16(496 * 16) == (512 - books::Layout::messageInset) * 16);
static_assert(dq5_layout_rect(true).x16(256 * 16) == 256 * 16);
static_assert(dq5_layout_rect(true).x16(512 * 16) == 448 * 16);
static_assert(dq5_layout_rect(false).x16(512 * 16) == 512 * 16);

// Only move complete window families. A frame and its contents have adjacent
// depth values. The glyph pass insets the top scissor by six pixels, except
// for message windows which use a separate nearly full-width clip.
struct Dq5Placement {
    int shift = 0; // framebuffer pixels after the compatibility transform
    int vertical = 0;
    int partySlot = -1;
    constexpr bool unchanged() const { return shift == 0 && vertical == 0 && partySlot < 0; }
};

// On a hit the game moves the message panel and just the injured
// character's card by two pixels. Match their resting anchors but keep
// the original vertices and clip offsets, including the shake.
static constexpr bool battle_anchor(int pos, int rest) {
    return pos >= rest - 2 && pos <= rest + 2;
}

static constexpr Dq5Placement dq5_placement(unsigned camera, int x, int y, int w, int h, bool contents) {
    const int bottom = y + h;
    // Fixed line breaks belong to the original frame. Only translate
    // side panels, leaving centered text, borders and cursors together.
    if (contents) {
        y -= 6;
        h += 6;
    }
    if (camera == unsigned(bianca::Scene::battle)) {
        // A one-line effect tag sits flush on its party card. Match both
        // passes by the card's top so the tag follows every selection lift.
        const int cardY = h == 32 ? y + h : y;
        if (w == 96 && (h == 96 || h == 32) && cardY >= 262 && cardY <= 286) {
            // The selection lift uses three stops. Scale the lift to fit
            // above the commands, never the hit offset relative to a stop.
            const int stop = 264 + ((cardY - 264 + 5) / 10) * 10;
            const int rest = battle_anchor(cardY, stop) ? stop : cardY;
            for (int slot = 0; slot < 4; ++slot)
                if (battle_anchor(x, 40 + 112 * slot))
                    return {0, 232 - (284 - rest) * 2 / 5 - rest, slot};
        }
        // Closing windows briefly extend the clip to row 439. The actual
        // geometry keeps the same top and width through the last draw.
        if (bottom == 435 || bottom == 439) {
            if (x == 40 && ((w == 208 && (y == 380 || y == 355)) || (w == 320 && y == 333)))
                return {-66};
            if (x == 360 && w == 144 && y == 333)
                return {42};
        }
        // Leave target labels and multi-column selection lists intact.
        return {};
    }
    if (camera != unsigned(bianca::Scene::field) && camera != unsigned(bianca::Scene::world))
        return {};
    // On cancel, the lower clip edge sweeps past the resting height.
    // The command and MP panels keep their origin and width throughout.
    if (x == 32 && y == 16 && w == 192)
        return {-60};
    // The party summary grows to the left in steps of one character.
    if (x + w == 496 && y == 328 && h == 104 && w >= 96 && w <= 336 && (w - 96) % 80 == 0)
        return {48};
    // Spell/party list and its cost and choice panels. The middle list stays centered.
    if (x == 64 && y == 16 && w == 128 && h == 192)
        return {-60};
    if (x == 352 && y == 16 && w == 144)
        return {48};
    return {};
}

static_assert([] {
    constexpr unsigned battle = unsigned(bianca::Scene::battle);
    for (int delta : {-2, 0, 2}) {
        // Message glyphs slide inside a clip with fixed horizontal bounds.
        if (!dq5_placement(battle, 40 + delta, 334, 432, 87, false).unchanged() ||
            !dq5_placement(battle, 40, 334 + delta, 432, 87, false).unchanged() ||
            !dq5_placement(battle, 8, 342 + delta, 496, 106 - delta, true).unchanged())
            return false;
        for (int slot = 0; slot < 4; ++slot) {
            for (int inset : {0, 6}) {
                const auto card = dq5_placement(battle, 40 + slot * 112 + delta, 284 + inset - delta, 96,
                                                96 - inset, inset != 0);
                if (card.partySlot != slot || card.vertical != -52)
                    return false;
                for (int stop : {264, 274, 284}) {
                    const int left = 40 + slot * 112 + delta, top = stop + inset - delta;
                    auto tag = dq5_placement(battle, left, top - 32, 96, 32 - inset, inset != 0);
                    auto lifted = dq5_placement(battle, left, top, 96, 96 - inset, inset != 0);
                    if (tag.partySlot != slot || lifted.partySlot != slot || tag.vertical != lifted.vertical)
                        return false;
                }
            }
        }
    }
    for (int bottom : {435, 439}) {
        if (dq5_placement(battle, 40, 380, 208, bottom - 380, false).shift != -66 ||
            dq5_placement(battle, 40, 361, 208, bottom - 361, true).shift != -66 ||
            dq5_placement(battle, 360, 333, 144, bottom - 333, false).shift != 42)
            return false;
    }
    return dq5_placement(battle, 40, 334, 432, 105, false).unchanged() &&
           dq5_placement(battle, 40, 264, 96, 96, false).vertical == -40 &&
           dq5_placement(battle, 40, 274, 96, 96, false).vertical == -46 &&
           dq5_placement(battle, 48, 284, 96, 96, false).shift == 0 &&
           dq5_placement(battle, 40, 334, 432, 80, false).unchanged();
}());
static_assert(dq5_placement(unsigned(bianca::Scene::battle), 40, 264, 96, 96, false).partySlot == 0);
static_assert(dq5_placement(unsigned(bianca::Scene::battle), 376, 290, 96, 90, true).partySlot == 3);
static_assert(dq5_placement(unsigned(bianca::Scene::field), 32, 22, 192, 76, true).shift == -60);
static_assert(dq5_placement(unsigned(bianca::Scene::world), 160, 328, 336, 104, false).shift == 48);
static_assert(dq5_placement(unsigned(bianca::Scene::battle), 146, 64, 96, 32, false).unchanged());
static_assert(dq5_placement(unsigned(bianca::Scene::field), 32, 16, 160, 82, false).shift == 0);
static_assert([] {
    for (unsigned camera : {unsigned(bianca::Scene::field), unsigned(bianca::Scene::world)}) {
        if (!dq5_placement(camera, 16, 308, 480, 124, false).unchanged() ||
            !dq5_placement(camera, 8, 316, 496, 132, true).unchanged())
            return false;
        for (int bottom : {98, 439, 214}) {
            for (int top : {16, 22}) {
                if (dq5_placement(camera, 32, top, 192, bottom - top, top == 22).shift != -60 ||
                    dq5_placement(camera, 352, top, 144, bottom - top, top == 22).shift != 48)
                    return false;
            }
        }
    }
    return true;
}());

// File pages draw the frontmost window first. Identify its inset fill
// after the black clear, independent of which dialog is currently on top.
// Unknown children keep their 4:3 coordinates within the same wide canvas.
static bool file_panel(const State &s) {
    if (s.queue[0].z != 0xffffbc || !dq5_window(s))
        return false;
    const auto &c = s.ctx[0];
    if ((c.tex0 & 0x3fff) != 0x3f48)
        return false;
    const unsigned left = c.scissor & 2047, right = (c.scissor >> 16 & 2047) + 1;
    const unsigned top = c.scissor >> 32 & 2047;
    const unsigned ox = c.xyoffset & 65535, oy = c.xyoffset >> 32 & 65535;
    return left + 8 < right && right <= 512 && top < 448 && s.queue[0].x == ox + (left + 4) * 16 &&
           s.queue[1].x == ox + (right - 4) * 16 && s.queue[0].y == oy + (top + 4) * 16;
}

// The game animates closing windows by changing the bottom clip line.
// Use the fixed top edge and width for both the frame and the text pass.
static constexpr Dq5Placement file_placement(int x, int y, int w, unsigned z) {
    const bool contents = z & 1;
    if (contents)
        y -= 6;
    // Keep the opening commands at the same left anchor at every depth.
    if (x == 32 && y == 16 && w == 224)
        return {-48};
    // Sound goes opposite the commands. The volume and message speed
    // controls share a row below the name grid without moving the grid.
    if (x == 300 && y == 122 && w == 160)
        return {63, -106};
    if (x == 188 && y == 204 && w == 272)
        return {-169, 130};
    if (x == 156 && y == 286 && w == 304)
        return {67, 48};
    // Center the confirmation between the commands and sound settings.
    if (x == 360 && y == 104 && w == 96)
        return {-114, -77};
    // Move the edit field and the character grid as a pair below the action panel.
    if (x == 176 && y == 88 && (w == 160 || w == 176))
        return {w == 160 ? 0 : -6, 26};
    if (x == 32 && y == 128 && w == 432)
        return {6, 26};
    if (x == 256 && y == 16 && w == 128)
        return {120};
    if (x == 16 && y == 90 && w == 480)
        return {0, 14};
    return {};
}

static_assert(file_placement(16, 308, 480, 0xffffbc).unchanged());
static_assert(file_placement(8, 316, 496, 0xffffbd).unchanged());
static_assert(file_placement(32, 22, 224, 0xffffbd).shift == -48);
static_assert(file_placement(32, 16, 224, 0xffffbc).vertical == 0);
static_assert(file_placement(300, 128, 160, 0xffffbd).vertical == -106);
static_assert(file_placement(188, 204, 272, 0xffffba).vertical + 204 ==
              file_placement(156, 292, 304, 0xffffbd).vertical + 286);
static_assert(file_placement(32, 16, 224, 0xffffb8).shift == -48);
static_assert(file_placement(16, 96, 480, 0xffffbd).vertical == 14);
static_assert(file_placement(176, 88, 176, 0xffffbc).vertical ==
              file_placement(32, 134, 432, 0xffffbb).vertical);

// Keep the game's live book text, separator, scrolling arrow and page animation.
// The companion command window is drawn in output pixels on the same grid.
static void journal_layout(State &ui) {
    using L = books::Layout;
    auto &ctx = ui.ctx[0];
    const int ox = ctx.xyoffset & 65535, oy = ctx.xyoffset >> 32 & 65535;
    const int x = ctx.scissor & 2047, right = (ctx.scissor >> 16 & 2047) + 1;
    const int y = (ctx.scissor >> 32) & 2047, bottom = (ctx.scissor >> 48 & 2047) + 1;
    const int top = y - ((ui.queue[0].z & 1) ? 6 : 0);
    const bool journal = x == 16 && top == 90 && right == 496;
    const bool confirm = x == 360 && top == 104 && right == 456;
    const bool wide = ps2::widescreen_wanted() && dq5_ui_wide();
    auto px = [&](int u) {
        if (journal)
            return L::x16(u);
        // The confirmation sits below the book, above the original prompt.
        return 256 * 16 + (u - 256 * 16) * 3 / 4 + (confirm ? -38 * 16 : 0);
    };
    auto py = [&](int v) { return L::y16(v + 16 * (journal ? L::top - 90 : confirm ? 127 : 0), wide); };
    for (int i = 0; i < 2; ++i) {
        auto &v = ui.queue[i];
        v.x = ox + px(int(v.x) - ox);
        v.y = oy + py(int(v.y) - oy);
    }
    // Keep the row spacing, but fit each glyph to its original aspect.
    // The page number and time use full-width cells on the Japanese disc.
    if (journal && ((ctx.tex0 & 0x3fff) == 0x3f6c || (!(ui.prim & 0x10) && (ui.queue[0].z & 1)))) {
        auto &a = ui.queue[0];
        auto &b = ui.queue[1];
        const int dy = int(b.y - a.y) * (360 - L::journalWidth) / (2 * 360);
        a.y += dy;
        b.y -= dy;
    }
    ctx.scissor = (ctx.scissor & ~0x07ff07ff07ff07ffull) | unsigned(px(x * 16) / 16) |
                  (unsigned((px(right * 16) - 1) / 16) << 16) | (std::uint64_t(py(y * 16) / 16) << 32) |
                  (std::uint64_t((py(bottom * 16) - 1) / 16) << 48);
}

static bool dq5_layout_ui(State &ui, unsigned camera) {
    auto &ctx = ui.ctx[0];
    const auto rect = dq5_layout_rect(true);
    const int origin = int(ctx.xyoffset & 65535);
    const int x0 = ctx.scissor & 2047, x1 = (ctx.scissor >> 16 & 2047) + 1;
    const int y0 = ctx.scissor >> 32 & 2047, y1 = (ctx.scissor >> 48 & 2047) + 1;
    const bool contents = (ui.queue[0].z & 1) != 0;
    const auto place = !camera ? file_placement(x0, y0, x1 - x0, ui.queue[0].z)
                       : wide_ui.load(std::memory_order_relaxed)
                           ? dq5_placement(camera, x0, y0, x1 - x0, y1 - y0, contents)
                           : Dq5Placement{};
    // Share the resting cards' top, bottom and fill. Keep the end caps
    // around lone or moving cards. The original text clips never grow.
    int lo = 0, hi = 0;
    if (!contents && place.partySlot >= 0 && y1 - y0 == 96 && y0 == 284 &&
        x0 == 40 + 112 * place.partySlot) {
        const unsigned mask = books::restingCards.load(std::memory_order_relaxed);
        const unsigned bit = 1u << place.partySlot;
        if (mask & bit) {
            const bool before = mask & (bit >> 1), after = mask & (bit << 1);
            // The fill starts four source units inside the rim.
            const bool fill = (ctx.tex0 & 0x3fff) == 0x3f48;
            lo = before ? (fill ? 9 : 6) : 0;
            hi = after ? (fill ? 9 : 6) : 0;
            if (!fill && (before || after)) {
                // Low-health ink belongs to the member, not the shared rim.
                for (int i = 0; i < 2; ++i) {
                    auto &v = ui.queue[i];
                    v.r = v.g = v.b = std::max({v.r, v.g, v.b});
                }
                const int col = ui.queue[0].u / 256, row = ui.queue[0].v / 256;
                if ((before && col == 0) || (after && col == 2)) {
                    if (row == 1) return false;
                    // Substitute a straight piece for each inner corner.
                    ui.queue[0].u = 264;
                    ui.queue[1].u = 504;
                }
            }
        }
    }
    const int left = rect.x16(x0 * 16) / 16 + place.shift - lo;
    const int right = (rect.x16(x1 * 16) - 1) / 16 + place.shift + hi;
    for (int i = 0; i < 2; ++i) {
        auto &v = ui.queue[i];
        v.y += place.vertical * 16;
        const int source = int(v.x) - origin;
        const int edge = source < (x0 + 48) * 16 ? -lo : hi;
        v.x = origin + rect.x16(source) + (place.shift + edge) * 16;
    }
    ctx.scissor = (ctx.scissor & ~0x07ff07ff07ff07ffull) | unsigned(left) | (unsigned(right) << 16) |
                  (std::uint64_t(y0 + place.vertical) << 32) |
                  (std::uint64_t(std::min(y1 - 1 + place.vertical, camera ? 2047 : 447)) << 48);
    return true;
}

[[gnu::always_inline]] static inline void draw_packet(State &s, unsigned prim, int needed) {
    // Apply the same panel placement to frames, clips and glyphs.
    // Restrict the correction to UI sprites, preserving UVs and fades.
    auto paint = [needed](const State &packet) {
        if (trace::any() && !trace::draw(packet, needed))
            return;
        if (cpu_raster())
            raster::draw(packet, packet.queue, needed);
#ifdef PS2_GPU
        if (gpu_on())
            model::capture.draw(packet, needed, trace::g_path);
#endif
    };
    const auto attr = (s.prmodecont & 1u) ? s.prim : s.prmode;
    const auto z = s.queue[0].z;
    const auto camera = (prim == 5 || prim == 6) && trace::g_path == 3 && (attr & 0x350) == 0x150
                            ? dq5_wide_camera.load(std::memory_order_relaxed)
                            : 0u;
    auto &file = files[s.ctx[0].frame & 0x1ffu];
    if (prim == 6 && trace::g_path == 3 && !camera) {
        if (z == 1 && !(attr & 0x10) && s.queue[1].x - s.queue[0].x == 512 * 16 &&
            s.queue[1].y - s.queue[0].y == 448 * 16) {
            file = dq5_file_scene.load(std::memory_order_relaxed) && dq5_ui_wide() ? FilePage::cleared
                                                                                   : FilePage::none;
        } else if (file == FilePage::cleared) {
            file = file_panel(s) ? FilePage::menu : FilePage::none;
        }
    }
    if (prim == 5 && camera == unsigned(bianca::Scene::world) && z == 0xc80000) {
        const auto tex = s.ctx[0].tex0;
        // The feather uses the same page at 64x64. Only the 512x512
        // indexed tiles identify an atlas rather than the ordinary sky.
        if ((tex & 0x3fffu) == 0x3800 && ((tex >> 20) & 63u) == PSMT8 && ((tex >> 26) & 255u) == 0x99u &&
            ((tex >> 37) & 0x3fffu) == 0x3f00)
            atlas_page[s.ctx[0].frame & 0x1ffu] = true;
    }
    const auto pc = books::view();
    // The field's final full-screen blend uses FIX=0x80 for solid
    // black. Wait until at least one fifth of the picture shows.
    if (pc.page == books::load && prim == 6 && trace::g_path == 3 && z == 0xfffffa &&
        s.queue[1].x - s.queue[0].x == 512 * 16 && s.queue[1].y - s.queue[0].y == 448 * 16 &&
        (s.ctx[0].alpha & 255) == 0x66 && ((s.ctx[0].alpha >> 32) & 255) <= 0x66) {
        auto expected = books::Arrival::waiting;
        books::arrival.compare_exchange_strong(expected, books::Arrival::visible);
    }
    const auto hidden = [&] {
        if (!pc.page || prim != 6 || trace::g_path != 3 || !dq5_window(s))
            return false;
        auto clip = s.ctx[0].scissor;
        int x = clip & 2047, y = int(clip >> 32 & 2047) - ((z & 1) ? 6 : 0);
        int width = int(clip >> 16 & 2047) + 1 - x;
        if (y == 16 && x == 256 && (width == 128 || width == 98))
            return true; // slot selector
        if (pc.journal() &&
            ((pc.row && x == 16 && y == 90 && width == 480) ||
             (pc.choice && x == 360 && y == 104 && width == 96)) &&
            (s.ctx[0].tex0 & 0x3fff) == 0x3f38 && s.queue[0].u == 48 * 16 + 8 && s.queue[0].v == 8)
            return true; // the active row now has the native command cursor
        if (pc.page == books::church)
            return y >= 300;
        if (pc.page == books::list && pc.message == 12)
            return false;
        if (x == 32 && y == 16 && width == 224)
            return true;
        return pc.page != books::name && pc.page != books::list;
    };
    if (hidden()) {
        // Keep the GS queue and window stack intact, omitting only the replaced draws.
    } else if (pc.journal() && prim == 6 && trace::g_path == 3 && dq5_window(s)) {
        State ui = s;
        journal_layout(ui);
        paint(ui);
    } else if (prim == 5 && camera == unsigned(bianca::Scene::world) && z == 1 && world_strip(s)) {
        atlas_page[s.ctx[0].frame & 0x1ffu] = false;
        State sky = s;
        // Add one repeat to avoid a negative U when the layer scrolls.
        // Both rasterizers consume these widened coordinates as floats.
        constexpr int extra = (511 * 16 + 3) / 6;
        for (int i = 0; i < needed; ++i) {
            auto &v = sky.queue[i];
            v.u += 512 * 16 + (v.x == (s.ctx[0].xyoffset & 65535u) ? -extra : extra);
        }
        paint(sky);
    } else if (prim == 6 && trace::g_path == 3 &&
               ((attr & 0x350) == 0x150 ||
                // Unavailable glyphs on imported cards use a solid box.
                (!camera && (attr & 0x350) == 0x100 && (z & 1) && s.queue[1].x - s.queue[0].x == 16 * 16 &&
                 s.queue[1].y - s.queue[0].y == 21 * 16 - 1)) &&
               (camera ? (camera != unsigned(bianca::Scene::world) || !atlas_page[s.ctx[0].frame & 0x1ffu])
                       : (file == FilePage::menu && dq5_file_scene.load(std::memory_order_relaxed))) &&
               dq5_window(s)) {
        State ui = s;
        if (dq5_layout_ui(ui, camera))
            paint(ui);
    } else {
        paint(s);
    }
}
#endif
