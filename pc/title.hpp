#pragma once
#include "menu.hpp"
#include "journal.hpp"
#include "font_catalog.hpp"
#include "window_profile.hpp"
#include "confirm.hpp"
#include "ps2/os.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace books {
// Native-resolution DQ-style windows. These use dedicated open-font masks,
// so no translated disc strings or raster captures are needed for the host.
namespace labels {
enum Id : unsigned {
    none = 22, ascii,
#define BIANCA_LABEL(key, ...) key,
#include "words.hpp"
#undef BIANCA_LABEL
    padA, padB, padY, padCross, padCircle, padTriangle, count
};
inline const char *english(unsigned id) {
    static constexpr const char *words[] = {
#define BIANCA_LABEL(key, en, ...) en,
#include "words.hpp"
#undef BIANCA_LABEL
    };
    static constexpr const char *buttons[] = {"A", "B", "Y", "Cross", "Circle", "Triangle"};
    if (id >= padA && id < count) return buttons[id - padA];
    return id > ascii && id < padA ? words[id-ascii-1] : "";
}
}
// Shared title, settings and book geometry. Round the row pitch once,
// then use that same integer for text, cursor, borders and mouse targets.
struct Grid {
    int w, h, canvas, tall;
    float scale;
    int cap, step, gap, left, top, width, pad, font;
    int messageLeft, messageWidth;
    bool wideLayout;
    int x(int pos) const { return (w - canvas) / 2 + (pos * canvas + 256) / 512; }
    int y(int pos) const { return (h - tall) / 2 + (pos * tall + 224) / 448; }
    int px(int n) const { return std::max(1, int(n * scale + .5f)); }
    Grid(int w, int h, bool wide, bool retro) : w(w), h(h), wideLayout(wide) {
        // Match the 222 active lines of the 240-line Retro viewport.
        int viewport = std::min(w, h * (wide ? 16 : 12) / 9);
        canvas = std::max(1, retro ? (viewport * 222 + 120) / 240 : viewport);
        tall = canvas * 9 / 16;
        scale = canvas / 1280.f;
        cap = px(11);
        step = px(41);
        gap = 2 * cap + px(3);
        left = x(Layout::left);
        // Keep one stable hint span across selection changes and translations.
        messageLeft = wide ? x(Layout::messageInset) : left;
        messageWidth = (wide ? x(512 - Layout::messageInset) : x(Layout::end)) - messageLeft;
        top = y(Layout::top) + cap;
        width = x(Layout::left + Layout::width) - left;
        pad = px(44);
        font = typography::FontSize::pixels(px(desk::option(0) ? 38 : 34), step);
    }
};
// Only animate a single step in the same list. Input, hit testing and the
// selected item change immediately. Page changes and wrapping snap to place.
struct Cursor {
    int panel = -1, target = 0;
    unsigned start = 0, last = 0;
    float from = 0;
    float at(unsigned now) const {
        const float t = std::min(1.f, (now - start) / 72.f);
        return target + (from - target) * (1 - t) * (1 - t);
    }
    float move(int id, int y, int pitch, unsigned now) {
        if (panel != id || now - last > 100 || std::abs(y - target) > pitch + 1) {
            from = float(y);
            start = now;
        } else if (y != target) {
            from = at(now);
            start = now;
        }
        last = now;
        target = y;
        panel = id;
        return at(now);
    }
};
struct Commands {
    Cursor cursor;
    struct Glyph {
        float advance;
        typography::Mask mask;
        unsigned index;
        float bitmapStep = 0;
        float step() const { return typography::FontMetrics{advance, bitmapStep}.at(typography::style); }
    };
    std::vector<Glyph> line[labels::count];
    std::unordered_map<unsigned, typography::Mask> alternates;
    std::unordered_map<unsigned, float> chatAdvances;
    typography::FontCatalog catalog;
    bool japanese = false;
    const typography::FontCatalog::Grid *chatGrid(unsigned code) const {
        if (japanese)
            if (auto g = catalog.grid(0x50000000u | code)) return g;
        return catalog.grid(typography::companion | code);
    }
    const typography::Mask *chatMask(unsigned code) {
        const unsigned key = typography::companion | code;
        auto it = alternates.find(key);
        if (it != alternates.end()) return &it->second;
        if (auto grid = chatGrid(code)) {
            auto &result = alternates[key];
            catalog.unpack(*grid, result.data());
            return &result;
        }
        return nullptr;
    }
    int left = 0, top = 0, width = 0, step = 0, gap = 0;
    bool loaded = false, rtl = false;
    void read() {
        loaded = true;
        auto path = ps2::os::env("BIANCA_COMMAND_FONT");
        if (path.empty())
            path = ps2::os::env("BIANCA_HD_UI");
        std::ifstream f(ps2::os::path(path), std::ios::binary);
        if (!catalog.read(f)) return;
        using Entry = typography::FontCatalog::Entry;
        const auto &rows = catalog.rows;
        auto l = ps2::os::env("BIANCA_TRANSLATION") == "ds-en" ? "en" : ps2::os::env("DQ5_LANGUAGE");
        rtl = l == "ar";
        japanese = l == "ja";
        unsigned group = l == "ko" ? 19 : l == "es" ? 13 : rtl ? 7 : l == "zh" ? 5 : l == "ja" ? 6 : 4;
        std::unordered_map<unsigned, Entry> offsets;
        for (auto r : rows) {
            if (r.id & typography::alternate) offsets.emplace(r.id ^ typography::alternate, r);
            // Latin-1 and General Punctuation (curly quotes and ellipsis).
            if ((r.id & ~0xffu) == typography::companion || (r.id & ~0xffu) == (typography::companion | 0x2000u)) {
                chatAdvances[r.id] = r.advance / 16;
                auto &mask = alternates[r.id];
                if (!f.seekg(12 + 16384ull * r.mask).read((char *)mask.data(), mask.size())) return;
            }
        }
        for (auto r : rows) {
            unsigned i = (r.id & 65535) / 128, pos = r.id & 127;
            if ((r.id >> 16) == 10) {
                // Use the same masks as embedded game prompts.
                const unsigned code = r.id & 65535;
                if (code == 256 || code == 257) i = labels::padA + code - 256;
                else if (code == 259) i = labels::padY;
                else if (code >= 262 && code <= 264) i = labels::padCross + code - 262;
                else continue;
                pos = 0;
            } else if ((r.id >> 16) != group || i >= labels::padA) continue;
            if (pos != line[i].size() || !(r.advance >= 2 && r.advance <= 18)) break;
            Glyph g;
            g.advance = r.advance / 16;
            g.index = catalog.packed ? r.id : r.mask;
            if (auto grid = catalog.grid(r.id)) {
                g.bitmapStep = grid->advance / 16;
                catalog.unpack(*grid, alternates[g.index].data());
            } else if (auto it = offsets.find(r.mask); it != offsets.end()) {
                g.bitmapStep = it->second.advance / 16;
                if (!catalog.hd(f, it->second.mask, alternates[g.index].data())) return;
            }
            if (!catalog.hd(f, r.mask, g.mask.data())) return;
            line[i].push_back(g);
        }
        for (int i = 0; i < 19; ++i)
            if (line[i].empty()) {
                for (auto &v : line)
                    v.clear();
                break;
            }
    }
    int rowY(int i) const { return top + i * step + (i >= 4 ? gap : 0); }
    int storyX() const { return left + width + gap / 2; }
    unsigned hit(int x, int y) const {
        if (view().manager()) {
            if (view().choice) return x>=left && x<left+width && y>=top+7*step ? (view().row-1)%7+1 : 0;
            int i = y-top;
            return step && x>=left && x<left+width && i>=0 && i<7*step ? 1+i/step : 0;
        }
        if (view().story()) {
            const int dy = y - rowY(create);
            if (step && x >= storyX() && x < storyX() + width && dy >= 0 && dy < 2 * step)
                return 1 + dy / step;
            return 0;
        }
        if (x >= left && x < left + width)
            for (int i = 0; i < 6; ++i)
                if (y >= rowY(i) && y < rowY(i) + step)
                    return i + 1;
        return 0;
    }
    static unsigned asciiIndex(unsigned char c) {
        return c >= 32 && c < 127 ? c - 32 : '?' - 32;
    }
    float measure(unsigned id, std::string_view dynamic = {}) const {
        if (id == labels::ascii) {
            float length = .15f;
            for (unsigned char c : dynamic)
                length += line[id].size() == 95 ? line[id][asciiIndex(c)].step() : .6f;
            return length;
        }
        if (line[id].empty() && id > labels::ascii)
            return std::max(1.f, float(std::string_view(labels::english(id)).size()) * .57f);
        if (line[id].empty())
            return id >= 21 ? 19.f : id < 6 ? 9.f : 13.f;
        float sum = 0;
        for (const auto &g : line[id])
            sum += g.step();
        return sum + .15f;
    }

    int commandFont(const Grid &grid) const {
        int unit = grid.font;
        int width = grid.width - grid.pad - grid.px(12);
        for (unsigned i = 0; i < 6; ++i)
            unit = typography::WindowLayout::fit(measure(i), width, unit);
        return std::max(1, unit);
    }

    struct Ink {
        quickmenu::Picture &p;
        bool field = false;
        unsigned backing = 128;
        // All drawing coordinates are in physical window pixels.
        void dot(int x, int y, int r, int g, int b, int a = 255) {
            x -= p.x;
            y -= p.y;
            if (unsigned(x) < unsigned(p.width) && unsigned(y) < unsigned(p.height))
                p.rgba[y * p.width + x] = r | (g << 8) | (b << 16) | (unsigned(a) << 24);
        }
        void gray(int x, int y, int value) { dot(x, y, value, value, value); }
        // SDL and WebGPU both consume straight alpha. Blend glyph coverage
        // over the backing here so the antialiased edges keep the scene below.
        void letter(int x, int y, int tone, int coverage, int offset) {
            x -= p.x;
            y -= p.y;
            if (!coverage || unsigned(x) >= unsigned(p.width) || unsigned(y) >= unsigned(p.height))
                return;
            if (field && x + offset < p.width && y + offset < p.height) {
                auto &shadow = p.rgba[(y + offset) * p.width + x + offset];
                if (!(shadow & 0xffffff))
                    shadow = std::max(unsigned(shadow >> 24), std::min(255u, backing + coverage * 3u / 8)) << 24;
            }
            auto &dst = p.rgba[y * p.width + x];
            unsigned behind = ((dst >> 24) * (255 - coverage) + 127) / 255;
            unsigned alpha = coverage + behind;
            unsigned value = (tone * coverage + (dst & 255) * behind + alpha / 2) / alpha;
            dst = (alpha << 24) | (value * 0x10101u);
        }
        // Evaluate the same signed distance and cross-section as the GPU.
        // For a named window y0 is still the top of the original body.
        void frame(int x0, int y0, int w, int h, float scale, bool dim = false, int tab = 0, int rise = 0,
                   bool rtl = false) {
            const float unit = std::max(.5f, scale * (720.f / 444));
            const float r = std::min(rim::radius, .5f * std::min(w, h) / unit);
            const int inset = int(typography::WindowLayout{float(w),float(h)}.inset() + .5f);
            const float cap = std::min(rim::name_radius, tab * .5f / unit);
            // Past both the corner and the rim every pixel is the same
            // backing. A name tab can only increase the interior distance.
            const int border = int(std::max(r, rim::depth) * unit) + 1;
            for (int y = -rise; y < h; ++y) {
                const int row = y0 + y - p.y;
                if (unsigned(row) >= unsigned(p.height)) continue;
                for (int x = 0; x < w; ++x) {
                    if (x == border && y >= border && y < h - border && w > 2 * border) {
                        const int left = std::max(0, x0 + border - p.x);
                        const int right = std::min(p.width, x0 + w - border - p.x);
                        if (left < right)
                            std::fill_n(p.rgba.begin() + row * p.width + left, right - left, backing << 24);
                        x = w - border - 1;
                        continue;
                    }
                    const float py = (y + .5f) / unit, px = (x + .5f) / unit;
                    float d = rim::distance(px, py, w / unit, h / unit, r);
                    if (tab && py < rim::depth + cap) {
                        float u = ((rtl ? w - 1 - x : x) + .5f - inset) / unit;
                        float tongue = rim::distance(u, py + rise / unit, tab / unit, rise / unit + 2 * cap, cap);
                        d = rim::merge(d, tongue, rim::joint);
                    }
                    if (d * unit < -.5f) continue;
                    if (d >= rim::depth) {
                        dot(x0 + x, y0 + y, 0, 0, 0, backing);
                        continue;
                    }
                    const float opacity = rim::opacity(d);
                    const float a = opacity * std::clamp(d * unit + .5f, 0.f, 1.f);
                    const int tone = int(255.f * rim::shade(d) / opacity * (dim ? .68f : 1.f) + .5f);
                    dot(x0 + x, y0 + y, tone, tone, tone, int(255 * a + .5f));
                }
            }
        }

        // A horizontal, faceted blade. Sample the silhouette at subpixel
        // positions so the hilt and bevel survive a small Deck viewport.
        void pointer(float tip, float cy, float scale, bool active, unsigned ticks) {
            scale = std::max(.36f, scale);
            if (field) {
                // Field commands use the small triangular selector. The
                // adventure book's sword belongs to the title screen.
                const float width = 17.f * scale;
                const int offset = std::max(1, int(scale * 2));
                for (int y = int(cy - width); y <= cy + width; ++y)
                    for (int x = int(tip - width - 1); x <= tip; ++x) {
                        float edge = std::min(x - tip + width, (tip - x) * .68f - std::abs(y - cy));
                        int a = int(255 * std::clamp(edge + .5f, 0.f, 1.f));
                        letter(x, y, active ? 255 : 146, a, offset);
                    }
                return;
            }
            if (active && !desk::option(2))
                tip += scale * 2.5f * std::sin(ticks * .0062831853f);
            constexpr unsigned outline = 0x4a270c;
            auto shade = [](float x, float y) -> unsigned {
                const float a = std::abs(y);
                if (x < -45 || x > 0 || a > 12)
                    return 0;
                if (x >= -26 && a <= std::min(5.f, -x * .49f)) {
                    if (a > std::min(4.f, -x * .49f - 1.f))
                        return outline;
                    if (a < .8f)
                        return 0xfffee4;
                    if (a > 3.f)
                        return y < 0 ? 0xffef9c : 0xb36b16;
                    return y < 0 ? 0xffd456 : 0xe59619;
                }
                float guard = x + 27.f - a * a * .026f;
                if (std::abs(guard) <= 3.f) {
                    if (a > 10.7f || std::abs(guard) > 2.f)
                        return outline;
                    if (a < 3.f)
                        return y < 0 ? 0xffef98 : 0xe89110;
                    return guard < 0 ? 0xffda58 : 0xd38221;
                }
                if (x < -38 && a + std::abs(x + 41.5f) < 5.f)
                    return a > 3 || x < -44 ? outline : y < 0 ? 0xffe488 : 0xce7f16;
                if (x >= -39 && x < -27 && a < 3)
                    return a > 2 ? outline : y < 0 ? 0xf5b942 : 0x99521c;
                return 0;
            };
            for (int y = int(cy - 13 * scale); y <= cy + 13 * scale; ++y)
                for (int x = int(tip - 46 * scale); x <= tip; ++x) {
                    int r = 0, g = 0, b = 0, n = 0;
                    for (int j = 0; j < 4; ++j)
                        for (int i = 0; i < 4; ++i) {
                            auto c = shade((x + (i + .5f) / 4 - tip) / scale, (y + (j + .5f) / 4 - cy) / scale);
                            if (!c)
                                continue;
                            r += c >> 16;
                            g += c >> 8 & 255;
                            b += c & 255;
                            ++n;
                        }
                    if (!n)
                        continue;
                    int a = n * 255 / 16;
                    if (active)
                        dot(x, y, r / n, g / n, b / n, a);
                    else {
                        int v = (r + 2 * g + b) / (6 * n);
                        dot(x, y, v, v, v, a);
                    }
                }
        }
    };

    // Game windows halve the scene before the display transfer. The host
    // overlay is blended afterwards. For the stock Hyllian pass the beam
    // and mask cancel in the ratio, leaving the exponent from display.wgsl.
    bool hyllian = false;
    Ink window(quickmenu::Picture &out, bool field) const {
        static const unsigned filtered = unsigned(std::lround(255 * (1 - std::pow(127. / 255, 2.4 / 2.2))));
        return {out, field, desk::option(1) ? 205u : hyllian ? filtered : 128u};
    }

    // The title task and its audio keep running behind settings. Save the
    // pixels under the moving sword so animation never rebuilds the page.
    struct Sword {
        std::vector<std::uint32_t> under;
        int panel{}, tip{}, target{}, pitch{}, left{}, top{}, width{}, height{};
        int renderScale{};
        float scale{};

        void paint(Ink ink, Cursor &cursor, unsigned now) {
            auto &p = ink.p;
            auto row = [&](int i) { return p.rgba.data() + (top + i) * p.width + left; };
            for (int i = 0; i < height; ++i)
                std::copy_n(under.data() + i * width, width, row(i));

            const float y = cursor.move(panel, target, pitch, now);
            const float s = std::max(.36f, scale);
            left = std::clamp(int(tip - 49 * s) - p.x - 1, 0, p.width);
            top = std::clamp(int(y - 13 * s) - p.y - 1, 0, p.height);
            width = std::clamp(int(tip + 3 * s) - p.x + 2, left, p.width) - left;
            height = std::clamp(int(y + 13 * s) - p.y + 2, top, p.height) - top;
            if (!width || !height) {
                height = 0;
                return;
            }
            under.resize(size_t(width) * height);
            for (int i = 0; i < height; ++i)
                std::copy_n(row(i), width, under.data() + i * width);
            ink.pointer(tip, y, scale, true, now);
        }
    } sword;

    void text(Ink ink, unsigned id, int x, int center, int unit, int tone, std::string_view dynamic = {}) const {
        int y = center - unit / 2;
        if (line[id].empty() || (id == labels::ascii && line[id].size() != 95)) {
            quickmenu::Menu::fallback(ink.p, x - ink.p.x, y - ink.p.y, unit, tone, id);
            return;
        }
        float pen = float(x);
        const bool ascii = id == labels::ascii;
        for (size_t i = 0; i < (ascii ? dynamic.size() : line[id].size()); ++i) {
            const auto &glyph = line[id][ascii ? asciiIndex(dynamic[i]) : i];
            auto mask = &glyph.mask;
            if (typography::style == typography::ds) {
                auto it = alternates.find(glyph.index);
                if (it != alternates.end()) mask = &it->second;
            }
            typography::paint<128>(ink, mask->data(), int(pen + .5f), y, unit, unit, tone, mask != &glyph.mask);
            pen += unit * glyph.step();
        }
    }

    unsigned button(confirm::Button b) const {
        if (b == confirm::none) return confirm::ps ? labels::padTriangle : labels::padY;
        return (confirm::ps ? labels::padCross : labels::padA) + (b == confirm::right);
    }

    // Keep each icon next to its own verb, including in right-to-left text.
    void legend(Ink ink, unsigned icon, unsigned verb, int cx, int cy, int size, int available) const {
        auto iconWidth = line[icon].empty() ? measure(icon) : 1.f;
        int unit = typography::WindowLayout::fit(measure(verb) + iconWidth + .38f, available, size);
        int word = int(measure(verb) * unit), gap = unit / 3;
        int span = int(unit * iconWidth), start = cx - (word + gap + span) / 2;
        text(ink, icon, start + (rtl ? word + gap : 0), cy, unit, 255);
        text(ink, verb, start + (rtl ? 0 : span + gap), cy, unit, 255);
    }

    void chooseButton(const Grid &g, quickmenu::Picture &out) {
        using namespace labels;
        if (!loaded) read();
        auto &pick = confirm::picker;
        auto chosen = pick.pending;
        auto other = chosen == confirm::bottom ? confirm::right : confirm::bottom;
        auto px = [&](int n) { return g.px(n); };
        int cx = g.w / 2, cy = g.h / 2, width = px(850), height = px(212);
        out.x = cx - width / 2;
        out.y = cy - height / 2;
        out.width = width;
        out.height = height;
        out.rgba.assign(size_t(width) * height, 0);
        Ink ink = window(out, view().page == game);
        ink.frame(out.x, out.y, width, height, g.scale);
        int a = cx - (rtl ? -1 : 1) * px(194), b = 2 * cx - a;
        if (chosen) {
            for (int col : {a, b}) {
                auto icon = button(col == a ? chosen : other);
                legend(ink, icon, col == a ? padOK : padBack, col, cy - px(56), px(37), px(364));
                if (!pick.failed)
                    legend(ink, icon, col == a ? useButton : retryButton, col, cy + px(4), px(32), px(364));
            }
        } else {
            for (auto key : {confirm::bottom, confirm::right}) {
                auto icon = button(key);
                bool fallback = line[icon].empty();
                int size = px(fallback ? 36 : 48);
                int shift = px(fallback && confirm::ps ? 100 : 48);
                int center = cx + (key == confirm::right ? shift : -shift);
                text(ink, icon, center - int((fallback ? measure(icon) : 1.f) * size) / 2, cy + px(1), size, 255);
            }
        }
        if (!chosen || pick.failed) {
            unsigned id = chosen ? savingFailed : choosePrompt;
            int unit = typography::WindowLayout::fit(measure(id), px(788), px(35));
            text(ink, id, cx - int(measure(id) * unit) / 2, chosen ? cy + px(4) : cy - px(58), unit, 255);
        }
        legend(ink, button(confirm::none), padExit, cx, cy + px(66), px(28), px(430));
    }

    void draw(int w, int h, quickmenu::Picture &out, bool wide, unsigned ticks, bool retro = false) {
        if (!loaded)
            read();
        const auto v = view();
        const bool story = v.story(), main = v.page == home && !story, parent = v.parent() || story;
        const Grid grid(w, h, wide, retro);
        const auto scale = grid.scale;
        const int canvas = grid.canvas, cap = grid.cap;
        auto x = [&](int pos) { return grid.x(pos); };
        auto y = [&](int pos) { return grid.y(pos); };
        auto px = [&](int n) { return grid.px(n); };
        left = grid.left;
        top = grid.top;
        step = grid.step;
        gap = grid.gap;
        width = grid.width;
        int unit = grid.font;
        auto begin = [&](int l, int t, int r, int b) {
            out.x = std::clamp(l, 0, std::max(0, w - 1));
            out.y = std::clamp(t, 0, std::max(0, h - 1));
            out.width = std::max(1, std::min(w, r) - out.x);
            out.height = std::max(1, std::min(h, b) - out.y);
            out.rgba.assign(size_t(out.width) * out.height, 0);
        };
        Ink ink = window(out, v.page == church);
        if (confirm::alert && v.page != repair) {
            using namespace labels;
            const auto issue = confirm::alert;
            const unsigned lines[]{
                issue == confirm::failedExit ? exitFailed :
                issue == confirm::changedCard ? cardMismatch :
                    issue == confirm::conflict ? saveClash : issue == confirm::storage ? saveStorage : saveDamaged,
                issue == confirm::failedExit ? exitRetry : issue == confirm::conflict ? saveChosen : savePreserved,
                issue == confirm::failedExit ? exitSkip : issue == confirm::changedCard ? cardResume :
                    issue == confirm::conflict ? savePreserved : issue == confirm::storage ? saveRetry : saveRecover,
                saveAccept};
            float longest = 1;
            for (auto id : lines) longest = std::max(longest, measure(id));
            unit = typography::WindowLayout::fit(longest, canvas - px(90), unit);
            const int box = int(longest * unit) + px(52), height = 4 * step + 3 * cap;
            const int x0 = (w - box) / 2, y0 = (h - height) / 2;
            begin(x0, y0, x0 + box, y0 + height);
            ink.frame(x0, y0, box, height, scale);
            for (int i = 0; i < 4; ++i)
                text(ink, lines[i], (w - int(measure(lines[i]) * unit)) / 2,
                     y0 + (i == 3 ? 2 : 1) * cap + i * step + step / 2, unit, 255);
            return;
        }
        if (v.manager()) {
            using namespace labels;
            constexpr unsigned ids[] = {eraseBook, fullCopy, sendCopy, readCopy, bringCopy, switchCopy,
                modelPick, resourcePick, accessPick, largeType, contrastType, steadyType, copyReturn};
            const unsigned page = v.message-200, n = v.row-1;
            const auto &rows = desk::catalog().pages[page];
            if (n>=rows.size()) return;
            const auto &item = rows[n];
            begin(x(24),y(16),x(488),y(430));
            auto label = [&](unsigned id, const std::string &value, int l, int r, int cy, int tone=255) {
                int size=typography::WindowLayout::fit(std::max(1.f,measure(id,value)), r-l, unit);
                text(ink,id,rtl?r-int(measure(id,value)*size):l,cy,size,tone,value);
            };
            width=x(252)-left;
            top=y(86);
            step=px(55);
            ink.frame(left,y(24),width,px(80),scale);
            label(page?ids[page]:manageLogs,{},left+grid.pad,x(249),y(49));
            ink.frame(left,top-cap,width,7*step+2*cap,scale);
            for (unsigned j=n/7*7; j<rows.size() && j<n/7*7+7; ++j) {
                auto &r=rows[j];
                int cy=top+step*(j%7)+step/2;
                bool named=!r.name.empty() && r.kind<desk::large;
                label(named?unsigned(ascii):ids[r.kind],named?r.name:"",left+grid.pad,x(244),cy,
                      (r.kind==desk::erase && !v.latest)?116:255);
                if (j==n) ink.pointer(left+px(32),cy,scale,true,ticks);
            }
            ink.frame(x(258),y(24),x(480)-x(258),y(331)-y(24),scale);
            auto detail=[&](unsigned id,const std::string &s,int at){label(id,s,x(270),x(469),y(at));};
            detail(ids[item.kind],{},51);
            if (item.kind>=desk::large && item.kind<=desk::steady)
                detail(desk::option(item.kind-desk::large)?copyOn:copyOff,{},96);
            else if (page && rows.size()==1) detail(copyNone,{},96);
            else if (!item.detail.empty()) detail(ascii,item.detail,94);
            else if (!page) detail(ascii,ps2::os::env("BIANCA_ACTIVE"),94);
            if (item.code) {
                static unsigned last=0;
                static journey::Entry entry;
                if (last!=item.code) {
                    last=item.code;
                    entry={};
                    auto key="BIANCA_PREVIEW_"+std::to_string(last);
                    auto file=ps2::os::env(key.c_str());
                    if (!file.empty()) entry.read(ps2::os::path(file));
                }
                const auto &photo=entry.photo;
                if (!photo.pixels.empty()) {
                    int a=x(270),b=x(468),hh=(b-a)*(photo.wide?9:12)/16;
                    for (int j=0;j<hh;++j) for(int i=0;i<b-a;++i) {
                        auto c=photo.pixels[(j*photo.h/hh)*photo.w+i*photo.w/(b-a)];
                        ink.dot(a+i,y(120)+j,c&255,c>>8&255,c>>16&255);
                    }
                    detail(ascii,entry.data.location,302);
                }
            }
            ink.frame(left,y(342),x(480)-left,px(119),scale);
            auto note=ps2::os::env("BIANCA_RESULT");
            unsigned msg=note=="ok"?copyDone:note=="bad"?copyFail:note=="wrong"?copyWrong:
                         note=="mod"?modBroken:copyHint;
            label(v.choice?unsigned(confirmCopy):msg,{},left+grid.pad,x(465),y(363));
            label(ascii,std::to_string(n+1)+" / "+std::to_string(rows.size())+"    "+ps2::os::env("BIANCA_ACTIVE"),
                  left+grid.pad,x(465),y(396),195);
            return;
        }
        if (main || parent) {
            const int pad = grid.pad;
            const int bottom = rowY(5) + step + cap;
            const bool shortcut = main && confirm::connected;
            const int hintEnd = x(Layout::end), hintBottom = y(426);
            const int hint = story ? (v.choice == 1 ? labels::storyOriginal : labels::storyAdded)
                                   : v.page == scan ? 13 : v.item == manage ? 22 : 21;
            const int hintWidth = std::min(px(1100), std::max(px(574), int(measure(hint) * unit) + px(80)));
            const bool explain = parent && ((v.row && !v.choice) || v.page == scan);
            const int hintY = y(355);
            if (story)
                begin(left - px(19), top - cap, hintEnd, hintBottom);
            else {
                const int right = parent ? std::max(w / 2 + hintWidth / 2 + 1, x(v.choice ? 328 : Layout::split) + px(52))
                                         : shortcut ? hintEnd : left + width;
                const int end = shortcut ? hintBottom : explain ? hintY + px(84) : v.choice ? y(297) : bottom;
                begin(left - px(19), top - cap, right, end);
            }
            ink.frame(left, top - cap, width, 4 * step + cap * 2, scale, parent);
            ink.frame(left, rowY(4) - cap, width, 2 * step + cap * 2, scale, parent);
            unit = commandFont(grid);
            for (unsigned i = 0; i < 6; ++i) {
                int cy = rowY(i) + step / 2;
                int tone = selectable(i, story ? View{home, create, v.latest, v.empty, 0} : v)
                               ? (parent ? (v.item == i ? 209 : 149) : 255)
                               : (parent ? 66 : 107);
                const int labelX = rtl ? left + width - px(12) - int(measure(i) * unit) : left + pad;
                text(ink, i, labelX, cy, std::max(1, unit), tone);
                if (v.item == i)
                    ink.pointer(left + pad - px(6), main ? cursor.move(0, cy, step, ticks) : float(cy), scale, main, ticks);
            }
            if (story) {
                int l = storyX(), t = rowY(create);
                ink.frame(l, t - cap, width, 2 * step + 2 * cap, scale);
                for (unsigned i = 0; i < 2; ++i) {
                    unsigned id = i ? labels::storyExtra : labels::storyClassic;
                    int cy = t + (int(i) * 2 + 1) * step / 2;
                    text(ink, id, rtl ? l + width - px(12) - int(measure(id) * unit) : l + pad, cy, unit, 255);
                    if (v.choice == i + 1)
                        ink.pointer(l + pad - px(6), cursor.move(2, cy, step, ticks), scale, true, ticks);
                }
                int box = grid.messageWidth;
                int height = step * 2 + 2 * cap;
                ink.frame(grid.messageLeft, hintBottom - height, box, height, scale);
                auto help = [&](unsigned id, int row, int size, int tone) {
                    int font = typography::WindowLayout::fit(measure(id), box - px(48), px(size));
                    text(ink, id, (w - int(measure(id) * font)) / 2,
                         hintBottom - height + cap + step * row + step / 2, font, tone);
                };
                help(hint, 0, 33, 255);
                help(labels::storyFixed, 1, 29, 193);
                return;
            }
            if (shortcut) {
                int size = px(26);
                int span = int(size * (measure(labels::changeButton) + measure(button(confirm::none)) + .4f)) + px(40);
                ink.frame(hintEnd - span, hintBottom - px(54), span, px(54), scale);
                legend(ink, button(confirm::none), labels::changeButton, hintEnd - span / 2,
                       hintBottom - px(27), size, span - px(30));
            }
            if (v.journal() && v.choice)
                ink.pointer(x(318), y(v.choice == 1 ? 248 : 271), scale * .9f, true, ticks);
            if (v.journal() && v.row) {
                int cy = y(Layout::rowCenter(v.row - 1));
                int pitch = y(Layout::rowCenter(1)) - y(Layout::rowCenter(0));
                ink.pointer(x(Layout::split) + px(32), v.choice ? float(cy) : cursor.move(1, cy, pitch, ticks),
                            scale * .88f, !v.choice, ticks);
            }
            if (explain) {
                ink.frame((w - hintWidth) / 2, hintY, hintWidth, px(84), scale);
                const int font = typography::WindowLayout::fit(measure(hint), hintWidth - px(48), px(33));
                text(ink, hint, (w - int(measure(hint) * font)) / 2, hintY + px(42), font, 255);
            }
            return;
        }
        if (v.page == repair) {
            constexpr unsigned lines[]{labels::needDS, labels::keepLog, labels::backTitle};
            float longest = 1;
            for (auto id : lines)
                longest = std::max(longest, measure(id));
            unit = typography::WindowLayout::fit(longest, canvas - px(90), unit);
            const int box = int(longest * unit) + px(52), height = 3 * step + 3 * cap;
            const int x0 = (w - box) / 2, y0 = (h - height) / 2;
            begin(x0, y0, x0 + box, y0 + height);
            ink.frame(x0, y0, box, height, scale);
            for (int i = 0; i < 3; ++i) {
                auto id = lines[i];
                text(ink, id, (w - int(measure(id) * unit)) / 2, y0 + (i == 2 ? 2 : 1) * cap +
                     i * step + step / 2, unit, 255);
            }
            return;
        }
        const bool title = v.page == name || v.page == list;
        unsigned id = v.page == name                      ? 11
                      : v.page == list || v.page == error ? v.message
                      : v.page == load                    ? 6
                      : v.page == save                    ? 7
                      : v.page == erase                   ? 16
                      : v.page == saved                   ? 17
                      : v.page == deleted                 ? 18
                                                          : 13;
        if (id == missingExpansion)
            id = labels::needDS;
        unit = typography::WindowLayout::fit(measure(id), canvas - px(210), unit);
        const int boxWidth = int(measure(id) * unit) + px(52);
        const int x0 = title ? left : (w - boxWidth) / 2;
        const int y0 = title ? top - cap : (h - step) / 2 - cap;
        begin(x0, y0, x0 + boxWidth, y0 + step + 2 * cap);
        ink.frame(x0, y0, boxWidth, step + cap * 2, scale);
        text(ink, id, x0 + px(26), y0 + cap + step / 2, unit, 255);
    }
};
inline Commands commands;
} // namespace books
