#pragma once
#include "cartridge.hpp"
#include "journal.hpp"
#include "title.hpp"

namespace companions {
struct Panel {
    Speech speech;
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
        const int height = px(178), w = px(944), x = (g.w - w) / 2, y = g.y(423) - height;
        out.x = x;
        out.y = y;
        out.width = w;
        out.height = height;
        out.rgba.assign(size_t(w) * out.height, 0);
        auto ink = books::commands.window(out, true);
        ink.frame(x, y, w, height, g.scale);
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
        auto text = [&](const Text &line, int left, int top, int font, int shade = 255) {
            float pen = float(left);
            if (speech.page.rtl) {
                pen = float(x + w - px(36));
                for (auto c : line)
                    pen -= font * lib.glyphs[c].advance / 46.f;
            }
            int side = std::max(1, font * 56 / 46);
            for (unsigned c : line) {
                const auto &glyph = lib.glyphs[c];
                for (int j = 0; j < side; j++)
                    for (int i = 0; i < side; i++) {
                        int alpha = glyph.alpha[((2 * j + 1) * 28 / side) * 56 + (2 * i + 1) * 28 / side];
                        if (alpha)
                            ink.letter(int(pen) + i, top + j, shade, alpha, px(2));
                    }
                pen += font * glyph.advance / 46.f;
            }
        };
        int left = x + px(portrait ? 181 : 30);
        text(speech.page.name, left, y + px(11), px(29));
        const int font = px(31), width = x + w - left - px(36);
        std::vector<Text> lines;
        auto &t = speech.page.line;
        for (size_t i = 0; i < t.size();) {
            size_t stop = i, word = i;
            int sum = 0;
            bool hard = false;
            while (stop < t.size()) {
                auto &glyph = lib.glyphs[t[stop]];
                if (glyph.code == '\n') {
                    hard = true;
                    break;
                }
                if (glyph.code == 32)
                    word = stop;
                sum += glyph.advance * font;
                if (stop > i && sum > width * 46)
                    break;
                ++stop;
            }
            if (!hard && (!lib.japanese || speech.page.rtl) && stop < t.size() && word > i)
                stop = word;
            if (lib.japanese && stop < t.size() &&
                std::u32string_view(U"\u3001\u3002\uff01\uff1f\u300d").find(lib.glyphs[t[stop]].code) !=
                    std::u32string_view::npos)
                ++stop;
            lines.emplace_back(t.begin() + i, t.begin() + stop);
            i = stop + unsigned(hard);
            while (i < t.size() && lib.glyphs[t[i]].code == 32)
                ++i;
        }
        total = unsigned(lines.size() + 2) / 3;
        if (total && page >= total)
            page = total - 1;
        for (int i = 0; i < 3 && page * 3 + i < lines.size(); ++i)
            text(lines[page * 3 + i], left, y + px(48 + 37 * i), font);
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
