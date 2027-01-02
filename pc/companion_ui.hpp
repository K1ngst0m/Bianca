#pragma once
#include "cartridge.hpp"
#include "journal.hpp"
#include "title.hpp"

namespace companions {
struct Panel {
    Speech speech;
    PartyList choices;
    int focus{}, top{}, step{}, left{}, right{};
    bool picking() const { return choices.token != 0; }
    void move(int n) {
        auto count = int(choices.rows.size());
        if (count) focus = (focus + n + count) % count;
    }
    bool choose() {
        if (choices.rows.empty()) return true;
        auto &row = choices.rows[focus];
        if (row.speech.page.line.empty()) return false;
        selected = (choices.token << 8) | unsigned(focus);
        speech = std::move(row.speech);
        choices = {};
        return false;
    }
    bool active{};
    size_t page{};
    unsigned total{};
    bool take() {
        if (!ready)
            return false;
        std::lock_guard guard(lock);
        if (!ready.exchange(false))
            return false;
        speech = std::move(next);
        choices = std::move(list);
        list = {};
        focus = 0;
        active = true;
        page = total = 0;
        return true;
    }
    bool advance() {
        if (page + 1 < total) {
            ++page;
            return false;
        }
        if (speech.advance()) {
            page = total = 0;
            return false;
        }
        return true;
    }
    void draw(const books::Grid &g, quickmenu::Picture &out) {
        const auto &lib = *library();
        auto px = [&](int n) { return g.px(n); };
        auto &commands = books::commands;
        if (!commands.loaded) commands.read();
        // Party Chat has a shorter line pitch than the main dialogue.
        // Keep the pen at the left edge of the bitmap, including accents.
        auto bitmapScale = [&](const Glyph &glyph) {
            return !lib.japanese && !lib.korean && !speech.page.rtl && glyph.code < 0x250
                       ? typography::LatinBitmap::command : 1.f;
        };
        auto advance = [&](const Glyph &glyph) {
            if (typography::style == typography::ds) {
                if (auto grid = commands.chatGrid(glyph.code))
                    return grid->advance * (56.f / 16) * bitmapScale(glyph);
                auto it = commands.chatAdvances.find(typography::companion | glyph.code);
                if (it != commands.chatAdvances.end()) return it->second * 56.f * bitmapScale(glyph);
            }
            return float(glyph.advance);
        };
        auto letter = [&](auto &ink, const Glyph &glyph, int x, int y, int side, int tone) {
            if (typography::style == typography::ds) {
                if (auto mask = commands.chatMask(glyph.code)) {
                    const int scaled = int(std::round(side * bitmapScale(glyph)));
                    typography::paint<128>(ink, mask->data(), x, y - (scaled - side) / 2, scaled, scaled, tone, true);
                    return;
                }
            }
            typography::paint<56>(ink, glyph.alpha, x, y, side, side, tone);
        };
        if (picking()) {
            namespace L = books::labels;
            int width = px(698);
            left = (g.w - width) / 2;
            right = left + width;
            int n = std::max(1, int(choices.rows.size()));
            step = g.step;
            top = (g.h - (n + 1) * step) / 2 + step;
            out.x = left - px(12);
            out.y = top - step - px(16);
            out.width = width + px(24);
            out.height = (n + 1) * step + px(32);
            out.rgba.assign(size_t(out.width) * out.height, 0);
            auto ink = commands.window(out, true);
            ink.frame(left, out.y, width, out.height, g.scale);
            auto label = [&](L::Id id, int cx, int cy, int width, int tone) {
                auto m = commands.measure(id, {});
                int size = typography::WindowLayout::fit(m, width, g.font);
                commands.text(ink, id, cx - int(size * m / 2), cy, size, tone, {});
            };
            label(L::chooseFriend, g.w / 2, top - step/2, width - px(50), 255);
            if (choices.rows.empty()) label(L::aloneNow, g.w / 2, top + step/2, width - px(50), 196);
            for (int i = 0; i < int(choices.rows.size()); ++i) {
                auto &row = choices.rows[i];
                int cy = top + i * step + step/2;
                if (focus == i) ink.pointer(left + px(36), cy, g.scale, true, SDL_GetTicks());
                bool silent = row.speech.page.line.empty();
                int tone = silent ? 155 : 255;
                auto status = !row.accessible ? L::unreachable : !row.alive ? L::unwell :
                              silent ? L::noReply : row.reserve ? L::inWagon : L::inFront;
                label(status, commands.rtl ? left + px(198) : right - px(165), cy, px(287), tone);
                float length = 0;
                for (auto c : row.name)
                    length += advance(lib.glyphs[c]) / 46.f;
                int size = typography::WindowLayout::fit(length, px(303), g.font);
                float x = commands.rtl ? right - px(38) - size * length : left + px(71);
                for (auto c : row.name) {
                    auto &glyph = lib.glyphs[c];
                    int side = size * 56 / 46;
                    letter(ink, glyph, int(x + .5f), cy - size / 2, side, tone);
                    x += size * advance(glyph) / 46.f;
                }
            }
            return;
        }
        const bool named = journey::speakerBox && !speech.page.name.empty();
        const int base = px(typography::BodySize::chat);
        const bool latin = !lib.japanese && !lib.korean && !speech.page.rtl;
        const int font = typography::FontSize::pixels(base, px(named || latin ? 38 : 34));
        // At 120% the inline credit needs more room above the three body
        // rows. Grow upwards so the last row still clears the page arrow.
        const int room = named ? 0 : 3 * std::max(0, font - px(34));
        const int height = px(178) + room, w = px(944), x = (g.w - w) / 2, y = g.y(423) - height;
        const typography::WindowLayout window{float(w), float(height)};
        const int rise = named ? int(window.rise() + .5f) : 0;
        float nameLength = 0;
        for (auto c : speech.page.name)
            nameLength += advance(lib.glyphs[c]) / 46.f;
        const int nameBase = px(named ? 31 : 29);
        int nameSize = typography::WindowLayout::fit(nameLength, w - px(120),
            typography::FontSize::pixels(nameBase, px(named ? 34 : 31)));
        const int tab = named ? int(window.tag(nameLength * nameSize)) : 0;
        const int nameX = int(window.inset() + (tab - nameLength * nameSize) * .5f + .5f);
        out.x = x;
        out.y = y - rise;
        out.width = w;
        out.height = height + rise;
        out.rgba.assign(size_t(w) * out.height, 0);
        auto ink = books::commands.window(out, true);
        ink.frame(x, y, w, height, g.scale, false, tab, rise, speech.page.rtl);
        int sz = px(144);
        const bool portrait = journey::portraits && speech.icon > 0 && speech.icon < 96;
        if (portrait) {
            for (int j = 0; j < sz; j++)
                for (int i = 0; i < sz; i++) {
                    auto p = lib.faces.data() + 4 * ((speech.icon * 48 + j * 48 / sz) * 48 + i * 48 / sz);
                    if (p[3])
                        ink.dot(x + px(17) + i, y + px(17) + j, p[0], p[1], p[2]);
                }
        }
        auto text = [&](const Text &line, int left, int top, int font, int rightPad = 0) {
            float pen = float(left);
            if (speech.page.rtl) {
                pen = float(x + w - (rightPad ? rightPad : px(36)));
                for (auto c : line)
                    pen -= font * advance(lib.glyphs[c]) / 46.f;
            }
            int side = std::max(1, font * 56 / 46);
            for (unsigned c : line) {
                const auto &glyph = lib.glyphs[c];
                letter(ink, glyph, int(pen + .5f), top, side, 255);
                pen += font * advance(glyph) / 46.f;
            }
        };
        int left = x + px(portrait ? 181 : 30);
        if (named)
            text(speech.page.name, x + nameX, y - rise + px(11) + (nameBase - nameSize) / 2, nameSize, nameX);
        else
            text(speech.page.name, left, y + px(11),
                 typography::WindowLayout::fit(nameLength, x + w - left - px(36), nameSize));
        const int width = x + w - left - px(36);
        std::vector<Text> lines;
        auto &t = speech.page.line;
        const auto breaks = typography::ParagraphLayout::wrap(t.size(), float(width), lib.japanese && !speech.page.rtl,
            [&](size_t i) { return lib.glyphs[t[i]].code; },
            [&](size_t i) { return advance(lib.glyphs[t[i]]) * font / 46.f; });
        for (auto [first, last] : breaks) lines.emplace_back(t.begin() + first, t.begin() + last);
        total = unsigned(lines.size() + 2) / 3;
        if (total && page >= total)
            page = total - 1;
        const int extra = font - base;
        for (int i = 0; i < 3 && page * 3 + i < lines.size(); ++i) {
            const int row = px((named ? 24 : 48) + 37 * i) + (i - 1) * extra / 2 - extra / 2 + room * (i + 1) / 3;
            text(lines[page * 3 + i], left, y + row, font);
        }
        if (page + 1 < total || speech.more()) {
            int a = x + w / 2, b = y + height - px(9);
            for (int i = 0; i < px(14); i++)
                for (int j = -i / 2; j <= i / 2; j++)
                    ink.gray(a + j, b - i, j == i / 2 ? 163 : 250);
        }
    }
};
inline Panel dialog;
} // namespace companions
