#pragma once
#include "journal.hpp"
#include "title.hpp"
#include "almanac_ui.hpp"
#include <ctime>

// Draw with the same command glyphs, bevels, cursor and safe area as the
// adventure log. This panel never owns a second OS window or an input loop.
namespace journey {
namespace L = books::labels;
enum class Panel { closed, write, read, history, atlas };
struct Browser {
    Panel panel = Panel::closed;
    int row = 0, count = 0;
    bool armed = false;
    int warning = -1;
    Entry records[slots];
    bool protectedSlot[slots]{};
    std::deque<Photo> log;
    int x = 0, top = 0, step = 0, right = 0;
    bool active() const { return panel != Panel::closed; }
    bool history() const { return panel == Panel::history; }
    void open(Panel p, const fs::path &dir) {
        panel = p;
        warning = -1;
        armed = false;
        row = 0;
        if (p == Panel::atlas) {
            almanac::reader.open();
            count = 0;
        } else if (history()) {
            std::lock_guard guard(lock);
            log = pages;
            count = int(log.size());
        } else {
            count = p == Panel::write ? manual : occupied(path(dir, lastSession)) ? slots : lastSession;
            std::uint64_t newest = 0;
            for (int i = 0; i < count; i++) {
                auto file = path(dir, i);
                records[i] = {};
                protectedSlot[i] = occupied(file) && !records[i].read(file, true, true);
                if (p == Panel::read && records[i].data.time > newest) {
                    row = i;
                    newest = records[i].data.time;
                }
            }
            if (p == Panel::write) {
                for (int i = 0; i < manual; i++)
                    if (!protectedSlot[i] && (protectedSlot[row] || records[i].data.time < records[row].data.time))
                        row = i;
            }
        }
    }
    void close() {
        panel = Panel::closed;
        log.clear();
    }
    void move(int n) {
        if (!count)
            return;
        armed = false;
        row = (row + n + count) % count;
    }
    bool select(int px, int py) {
        int dy = py - top;
        if (history() || px < x || px >= right || dy < 0 || !step || dy >= step * count)
            return false;
        if (row != dy / step)
            armed = false;
        row = dy / step;
        return true;
    }
    bool accept() {
        if (history()) {
            move(1);
            return false;
        }
        if (protectedSlot[row]) return false;
        if (!records[row].data.time)
            return panel == Panel::write;
        if (armed)
            return true;
        armed = true;
        return false;
    }
    static void image(books::Commands::Ink ink, const Photo &p, int x, int y, int w, int h, int inset = 0) {
        if (p.pixels.empty())
            return;
        for (int j = 0; j < h; j++)
            for (int i = inset; i < w - inset; i++) {
                Pixel c = p.pixels[(j * p.h / h) * p.w + i * p.w / w];
                ink.dot(x + i, y + j, c & 255, (c >> 8) & 255, (c >> 16) & 255);
            }
    }
    static L::Id area(std::string s) {
        if (s == "BATTLE")
            return L::battleArea;
        if (s == "WORLD")
            return L::worldArea;
        if (s.substr(0, 2) == "sn")
            return L::shipArea;
        if (s.empty())
            return L::mapArea;
        return s[0] == 'c' ? L::castleArea : s[0] == 's' ? L::townArea : s[0] == 'd' ? L::dungeonArea : L::mapArea;
    }
    static bool placeName(books::Commands::Ink ink, const char *name, int x, int cy, int room, int unit) {
        struct Item {
            unsigned mask;
            float advance;
            bool joined;
            char fallback;
        };
        std::vector<Item> run;
        float length = 0;
        auto b = reinterpret_cast<const unsigned char *>(name);
        for (; *b; b++) {
            unsigned code = *b;
            if (code == 0xaf || code == ' ')
                code = 0x8140;
            else if (code >= 128) {
                code = b[1] ? code * 256 + *++b : '?';
            }
            if (code == 0xe4c5 && books::commands.rtl)
                code = 0x8140;
            // Use the same proportional Latin advances as the command
            // font, including floor numbers embedded in Arabic names.
            if (code >= 33 && code < 127 && books::commands.line[L::ascii].size() == 95) {
                float advance = books::commands.line[L::ascii][code - 32].step();
                run.push_back({~0u, advance, false, char(code)});
                length += advance;
                continue;
            }
            auto it = glyphs.find(code);
            // The Korean disc blanks this kana for the space between words.
            if (code == typography::TextDecoder::koreanSpace && it == glyphs.end())
                it = glyphs.find(code = 0x8140);
            const bool missing = it == glyphs.end() || it->second >= masks.size();
            char fallback = missing && code != 0x8140 ? (code >= 32 && code < 127 ? char(code) : '?') : 0;
            auto pos = widths.find(code);
            const float advance = pos != widths.end() ? pos->second : code == 0x8140 ? .4f : code < 128 ? .6f : 1.f;
            run.push_back({missing ? ~0u : it->second, advance, pos != widths.end() && books::commands.rtl, fallback});
            length += advance;
        }
        if (!length || room <= 0)
            return false;
        unit = typography::WindowLayout::fit(length, room, unit);
        float pen = float(x) + (books::commands.rtl ? room - length * unit : 0);
        for (auto item : run) {
            if (item.mask < masks.size()) {
                const auto &mask = letterMask(item.mask);
                int w = item.joined ? std::max(1, int(unit * item.advance * 1.26f + .5f)) : unit;
                typography::paint<64>(ink, mask.data(), int(pen + .5f), cy - unit / 2, w, unit, 255, &mask != &masks[item.mask]);
            } else if (item.fallback) {
                books::commands.text(ink, L::ascii, int(pen + .5f), cy, unit, 255, {&item.fallback, 1});
            }
            pen += item.advance * unit;
        }
        return true;
    }
    void draw(const books::Grid &g, quickmenu::Picture &out, unsigned ticks, L::Id note = L::none) {
        if (panel == Panel::atlas) return almanac::reader.draw(g, out, ticks, placeName);
        auto &font = books::commands;
        if (!font.loaded)
            font.read();
        auto px = [&](int n) { return g.px(n); };
        int end = g.x(books::Layout::end);
        x = g.left;
        right = g.x(books::Layout::split) - g.gap / 2;
        step = g.step;
        top = g.top + step + g.gap;
        out.x = std::max(0, x - px(16));
        out.y = g.top - g.cap;
        out.width = end - out.x;
        const bool fieldPage = history() && count && g.wideLayout;
        out.height = g.y(fieldPage ? 441 : 426) - out.y;
        out.rgba.assign(size_t(out.width) * out.height, 0);
        auto ink = font.window(out, books::view().page != books::home);
        auto text = [&](L::Id id, int left, int cy, int space, std::string str = {}, bool center = false,
                        int tone = 255) {
            const float n = font.measure(id, str);
            int size = typography::WindowLayout::fit(n, space, g.font);
            if (center)
                left += (space - int(n * size)) / 2;
            else if (font.rtl && id != L::ascii)
                left += space - int(n * size);
            font.text(ink, id, left, cy, size, tone, str);
        };
        auto frame = [&](int left, int y, int w, int h) { ink.frame(left, y - g.cap, w, h + 2 * g.cap, g.scale); };
        auto hintLine = [&](L::Id id, int y) {
            frame(g.messageLeft, y, g.messageWidth, step);
            text(id, g.messageLeft + px(20), y + step / 2, g.messageWidth - px(40), {}, true);
        };
        if (note != L::none) {
            hintLine(note, g.y(366));
            return;
        }
        int y = g.top;
        frame(x, y, right - x, step);
        text(history()               ? L::diary
             : panel == Panel::write ? L::save
                                     : L::load,
             x + g.pad, y + step / 2, right - x - g.pad * 2, {}, true);
        if (history()) {
            const bool live = fieldPage && talking;
            int hintY = g.y(fieldPage ? 249 : 352);
            if (count) {
                auto &p = log[row];
                // Leave the live window to the game. Earlier pages sit just
                // above it so the two translucent text layers never collide.
                // The capture uses 444 active lines, not the 448-line host grid.
                const int pw = fieldPage ? (p.wide ? g.canvas : g.canvas * 3 / 4)
                                         : (end - x - px(20)) * (p.wide ? 4 : 3) / 4;
                const int ph = int(pw * (p.wide ? 9. / 16 : 3. / 4) * 127 / 444);
                const int liveY = (g.h - g.tall) / 2 + g.tall * 306 / 444;
                // Reserve the live name tab as well as the window below it.
                const int gap = px(9) + (speakerBox ? int(std::ceil(g.tall * rim::name_rise / 444)) : 0);
                const int pageY = fieldPage ? liveY - (live ? ph + gap : 0) : g.y(202) - ph / 2;
                const bool current = live && p.pageId && p.pageId == livePage;
                if (live && !current) {
                    // Dim the inactive window without replacing its silver rim.
                    for (int j = liveY + px(9); j < liveY + g.tall * 127 / 444 - px(9); ++j)
                        for (int i = g.messageLeft + px(10); i < g.messageLeft + g.messageWidth - px(10); ++i)
                            ink.dot(i, j, 0, 0, 0, 128);
                }
                if (!current && !p.text.empty()) {
                    const int top = fieldPage ? pageY : g.y(134);
                    const int bottom = fieldPage ? pageY + ph : g.y(287);
                    float factor = fieldPage ? pw / 512.f : float(end - x - px(44)) / (p.wide ? 360.f : 452.f);
                    float sy = factor * (p.wide ? 512.f * 9 / 16 : 512.f * 3 / 4) / 444;
                    if (!fieldPage)
                        sy = std::min(sy, (bottom - top) / 122.f);
                    const auto font = typography::style.load();
                    auto first = p.text.front();
                    first.replay(font);
                    const float requested = typography::FontSize::factor();
                    const float span = speakerBox ? Letter::resizedSpan(first.tabSpan, p.wide ? .75f : 1.f, requested) : 0.f;
                    const int rise = span ? int(rim::name_rise * sy + .5f) : 0;
                    const int tab = int(std::abs(span) * factor + .5f);
                    if (fieldPage) {
                        if (rise) hintY = std::min(hintY, top - rise - px(9) - step - g.cap);
                        ink.frame(g.messageLeft, top, g.messageWidth, bottom - top, g.scale, false, tab, rise,
                                  span < 0);
                    } else
                        ink.frame(x, top - g.cap, end - x, bottom - top + 2 * g.cap, g.scale, false, tab, rise,
                                  span < 0);
                    const float body = p.paragraph
                        ? typography::BodySize::scale(p.paragraph->script, requested, p.paragraph->sx)
                        : requested;
                    const auto layout = p.paragraph ? p.paragraph->layout(font, span != 0, body)
                                                    : typography::LayoutResult{};
                    for (auto c : p.text) {
                        c.replay(font);
                        // Subtracting two fractional sprite positions can put
                        // the same 18-unit em on opposite sides of 67.5 px.
                        // Stabilize extents before centering and rasterizing.
                        c.w = typography::WindowLayout::extent(c.w);
                        c.tabW = typography::WindowLayout::extent(c.tabW);
                        if (span && c.tabSpan) {
                            if (!c.tabW) continue;
                            c.x = c.tabX;
                            c.y = c.tabY;
                            c.w = c.tabW;
                            c.h = c.tabH;
                            if (!layout.overflow && layout.lines <= 3 && c.logical < layout.glyphs.size()) {
                                const auto pos = p.paragraph->position(layout.glyphs[c.logical], c.w);
                                c.x = pos.x;
                                c.y = pos.y;
                            }
                        }
                        c.resize(p.paragraph.get(), layout, span && c.tabSpan, span && c.name ? requested : body);
                        const auto &mask = letterMask(c.mask);
                        if (&mask != &masks[c.mask])
                            typography::LatinBitmap::scale(c.bitmapScale, c.x, c.y, c.w, c.h);
                        int w = std::max(1, int(std::round(c.w * factor))), h = std::max(1, int(std::round(c.h * sy)));
                        int left = int((x + end) / 2 + (c.x - 256) * factor);
                        int y = int(top + (c.y - 306) * sy);
                        typography::paint<64>(ink, mask.data(), left, y, w, h, 255, &mask != &masks[c.mask]);
                    }
                } else if (!current) {
                    // Bitmap pages cover the whole scanline. Show only the
                    // message, without shrinking the type or copying scenery.
                    int inset = fieldPage ? (pw - g.messageWidth) / 2 : 0;
                    image(ink, p, (g.w - pw) / 2, pageY, pw, ph, inset);
                }
                const int counter = right + g.gap;
                frame(counter, y, px(194), step);
                text(L::ascii, counter, y + step / 2, px(194),
                     std::to_string(count - row) + " / " + std::to_string(count), true);
                if (live) {
                    const int hint = counter + px(194) + g.gap;
                    frame(hint, y, end - hint, step);
                    text(L::flip, hint + px(10), y + step / 2, end - hint - px(20), {}, true);
                    return;
                }
            }
            if (!fieldPage && (count || talking)) ink.backing = 240;
            hintLine(count ? L::flip : L::noPages, hintY);
            return;
        }
        frame(x, top, right - x, step * count);
        for (int i = 0; i < count; i++) {
            int cy = top + i * step + step / 2;
            if (i == row)
                ink.pointer(x + g.pad - px(6), font.cursor.move(74, cy, step, ticks), g.scale, true, ticks);
            int tone = !protectedSlot[i] && (records[i].data.time || panel == Panel::write) ? 255 : 148;
            if (i == lastSession) {
                text(L::sessionSlot, x + g.pad, cy, right - x - g.pad - px(8), {}, false, tone);
                continue;
            }
            text(i < manual ? L::manualSlot : L::autoSlot, x + g.pad, cy, right - x - 2 * g.pad, {}, false, tone);
            text(L::ascii, right - g.pad, cy, g.pad - px(8), std::to_string((i < manual ? i : i - manual) + 1), true,
                 tone);
        }
        int split = g.x(books::Layout::split), width = end - split;
        int cy = g.top + step * 9 / 2 + g.gap / 2;
        frame(split, g.top, width, 9 * step + g.gap);
        const Entry &entry = records[row];
        auto &d = entry.data;
        if (!d.time)
            text(protectedSlot[row] ? L::unreadable : L::emptySlot, split, cy, width, {}, true, 205);
        else {
            // A narrow keyline keeps a saved view distinct when it shows
            // the same map as the live scene behind the window.
            const int h = step * 7 - px(18), w = h * (d.wide ? 16 : 12) / 9;
            const int left = split + (width - w) / 2, top = g.top + px(5);
            const int rim = px(1);
            for (int inset = rim * 2; inset > 0; --inset) {
                const int value = inset > rim ? 26 : 180;
                for (int i = -inset; i < w + inset; ++i) {
                    ink.gray(left + i, top - inset, value);
                    ink.gray(left + i, top + h - 1 + inset, value);
                }
                for (int j = -inset; j < h + inset; ++j) {
                    ink.gray(left - inset, top + j, value);
                    ink.gray(left + w - 1 + inset, top + j, value);
                }
            }
            if (entry.photo.pixels.empty())
                text(L::noPhoto, split, top + h / 2, width, {}, true, 205);
            else
                image(ink, entry.photo, left, top, w, h);
            int line = g.top + step * 7 + g.gap / 2 + step / 2;
            int col = split + px(214), room = width - px(236);
            text(L::site, split + px(24), line, px(155), {}, false, 207);
            std::string name = d.name;
            auto n = name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 .,-'()/");
            if (!name.empty() && n == std::string::npos) {
                text(L::ascii, col, line, room, name);
            } else {
                const bool prefix = font.rtl && n != std::string::npos && n > 0;
                int shift = prefix ? int(n) * g.font * 2 / 3 : 0;
                if (!placeName(ink, d.name + (prefix ? n : 0), col + shift, line, room - shift, g.font))
                    text(area(d.location), col, line, room);
                else if (prefix)
                    text(L::ascii, col + shift / 4, line, shift, name.substr(0, n));
            }
            text(L::whenSaved, split + px(24), line + step, px(155), {}, false, 207);
            auto t = std::time_t(d.time / 1000);
            std::tm time{};
#ifdef _WIN32
            localtime_s(&time, &t);
#else
            localtime_r(&t, &time);
#endif
            char s[32]{};
            std::strftime(s, sizeof s, "%Y-%m-%d  %H:%M:%S", &time);
            text(L::ascii, col, line + step, room, s);
        }
        const auto hint = protectedSlot[row]     ? L::saveRecover
                          : armed && row == warning ? L::cardCheck
                          : armed                   ? (panel == Panel::write ? L::replaceSlot : L::readSlot)
                          : panel == Panel::write   ? L::pickSlot
                                                    : L::pickLoad;
        hintLine(hint, g.y(355));
    }
};
inline Browser browser;
} // namespace journey
