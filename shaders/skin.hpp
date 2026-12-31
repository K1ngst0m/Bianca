#pragma once
#include "game_font.hpp"
#include "../../pc/speaker.hpp"
namespace ps2::gs::gpu::skin {
struct Ui : GameFont {
    void install(std::vector<uint32_t> &words) {
        tab = {};
        cache = {};
        journey::paragraph.reset();
        GameFont::install(words);
    }
    // Only the intact 480x124 event panel can acquire a tab. Its top
    // strip extends upward, so letters and border remain in the GS fade.
    struct Tab {
        speaker::Header label;
        typography::NameLayout other{};
        uint64_t frame = 0;
        float top = 0, sx = 1, width = 0, fit = 1, padding = 0;
        struct Run {
            unsigned index = 0, row = 0, logical = 0;
            float top = 0, first = 0, shift = 0, firstDx = 0, shiftDx = 0;
            bool body = false;
        } runs[2];
        unsigned inlineIndex[2]{};
    } tab{};
    static constexpr float rise = rim::name_rise;
    struct PageCache {
        std::string bytes, visible;
        std::shared_ptr<const typography::DialoguePage> page;
        typography::LayoutResult result, inlineResult;
        float size{};
        typography::Style style{};
    } cache;

    bool blank(unsigned code) const {
        return code == 32 || code == 0x8140 || (korean && code == typography::TextDecoder::koreanSpace);
    }
    typography::FontMetrics dimensions(unsigned code) const {
        auto it = dialogueCells.find(code);
        if (it == dialogueCells.end()) return {};
        auto [i, step] = it->second;
        if (i < latin.size() && latin[i].mask) {
            const auto m = latinMetrics(latin[i]);
            return {m.hd * 24 / 18, m.bitmap * 24 / 18 * typography::LatinBitmap::dialogue};
        }
        if (i < metrics.size()) return {metrics[i].advance * 4 / 3};
        if (japanese && i < japaneseMetrics.size()) return japaneseMetrics[i];
        if (japanese) return {std::clamp(step, 12.f, 24.f) * .92f};
        return {step};
    }
    void layoutBody(const speaker::Header &header) {
        using namespace typography;
        const auto font = style.load();
        const auto script = header.rtl         ? Script::arabic
                            : japanese         ? Script::japanese
                            : korean           ? Script::korean
                            : !metrics.empty() ? Script::chinese
                                               : Script::latin;
        const float top = tab.top + (script == Script::latin ? 11 : 10);
        if (!cache.page || cache.bytes != header.body || cache.visible != header.visible || cache.page->sx != tab.sx || cache.page->script != script ||
            cache.page->top != top) {
            cache.bytes = header.body;
            cache.visible = header.visible;
            auto page = std::make_shared<DialoguePage>();
            page->script = script;
            page->generatedBreaks = translatedMenus;
            page->sx = tab.sx;
            page->top = top;
            page->origin = 256 - (page->script == Script::latin ? 222 : 224) * tab.sx;
            page->body =
                TextDecoder::page(header.body, page->script, [this](unsigned code) { return dimensions(code); });
            page->inlineText =
                TextDecoder::page(header.visible, script, [this](unsigned code) { return dimensions(code); });
            cache.page = std::move(page);
            cache.size = 0;
            cache.result = {};
        }
        const float size = FontSize::factor();
        if (cache.size != size || cache.style != font) {
            cache.size = size;
            cache.style = font;
            const float body = BodySize::scale(script, size, tab.sx);
            cache.result = cache.page->layout(font, true, body);
            cache.inlineResult = cache.page->layout(font, false, body);
        }
        journey::paragraph = cache.page;
    }
    bool windowTop(uint32_t *r, uint64_t clip, float x, float end, float &y, float bottom) {
        float w = end - x;
        if ((w != 336 && w != 448) || bottom - y != 16 || y < rise ||
            (int((clip >> 48) & 2047) - int((clip >> 32) & 2047) + 1) != 124)
            return false;
        tab = {};
        journey::paragraph.reset();
        if (!journey::speakerBox && !journey::playing) return false;
        auto h = speaker::snapshot();
        if (!h && h.visible.empty() && !h.nativeRows) return false;
        const auto font = typography::style.load();
        float width = 0, other = 0;
        for (unsigned k = 0; k < h.count; k++) {
            unsigned code = h.codes[k];
            if (blank(code)) {
                width += 7;
                other += 7;
                continue;
            }
            auto metric = dimensions(code);
            if (metric.hd <= 0) return false;
            width += metric.at(font);
            other += metric.at(typography::cycle(font, 1));
        }
        tab.label = h;
        tab.frame = drawSerial;
        tab.sx = w / 448;
        tab.top = y;
        const typography::NameLayout label(width);
        tab.other = typography::NameLayout(other);
        tab.width = label.width;
        tab.fit = label.fit;
        tab.padding = label.padding;
        layoutBody(h);
        if (!h || !journey::speakerBox) return false;
        r[1] = (32786u << 16) | 1;
        r[25] = unsigned(journey::Letter::resizedSpan(tab.width, 1, cache.size)) | (w == 336 ? 65536u : 0u) | (h.rtl ? 131072u : 0u);
        y -= rise;
        return true;
    }
    // Keep both the original and named placements for the history viewer.
    // Shadow and foreground have independent pens and the same line breaks.
    bool credit(const Vertex &v, uint64_t frame, uint64_t clip, unsigned code, journey::Letter &c) {
        const auto &h = tab.label;
        if (!h || tab.frame != frame || int((clip >> 32) & 2047) != int(tab.top) + 8 ||
            c.y < tab.top - (h.nativeRows ? 22 : 0) || c.y >= tab.top + 80)
            return false;
        const bool shadow = v.r < 64 && v.g < 64 && v.b < 64;
        auto &run = tab.runs[shadow];
        constexpr float pitch = 30.f;
        // Scrolling shifts every baseline together, including the partially
        // clipped top row. Count from that row, not the window border.
        if (!run.top) run.top = c.y;
        const unsigned row = unsigned(std::max(0.f, std::round((c.y - run.top) / pitch)));
        const bool creditRow = h.creditRows & (1u << row);
        if (h.nativeRows && (!run.index || run.row != row)) {
            run.row = row;
            run.index = creditRow ? 0 : h.count + 1;
            run.body = false;
        }
        if (!h.nativeRows && row && run.index < h.count) return false;
        if (!run.index && !run.body) {
            run.first = c.x;
            run.firstDx = c.otherDx;
        }
        while (run.index < h.count && blank(h.codes[run.index])) ++run.index;
        c.tabSpan = tab.width * tab.sx * (h.rtl ? -1.f : 1.f);
        c.otherSpan = tab.other.width * tab.sx * (h.rtl ? -1.f : 1.f);
        if (run.index < h.count) {
            ++run.index;
            if (h.creditRows & ((1u << row) - 1)) return true;
            c.name = true;
            const float fit = tab.fit;
            // Keep the original bearings, full letter height and shadow offset.
            const float direction = h.rtl ? -1.f : 1.f;
            // Native dialogue starts at the first full cell. The Latin patch
            // adds two units of leading and joined Arabic overhangs the cell.
            const float bearing = h.rtl ? 13.5f : latin.empty() ? 16.f : 18.f;
            const float origin = 256 - direction * (240 - bearing) * tab.sx;
            const float inset = rim::name_offset + tab.padding - bearing;
            c.tabX = origin + (c.x - origin) * fit + direction * inset * tab.sx;
            const bool bitmap =
                c.mask < dsOffsets.size() && dsOffsets[c.mask] && typography::style == typography::ds;
            const float baseline = h.nativeRows ? cache.page->top + (shadow ? 2 : 0) : c.y;
            c.tabY = baseline - rise + (bitmap ? -1.f : 1.5f);
            c.tabW = c.w * fit;
            c.otherTabX = origin + (c.x + c.otherDx - origin) * tab.other.fit +
                          direction * (rim::name_offset + tab.other.padding - bearing) * tab.sx;
            c.otherTabY =
                baseline - rise +
                (c.captured == typography::hd && c.mask < dsOffsets.size() && dsOffsets[c.mask] ? -1.f : 1.5f);
            c.otherTabW = c.w * tab.other.fit;
            c.tabH = c.h;
            return true;
        }
        if (run.index == h.count) {
            ++run.index;
            if (code == h.delimiter || code == 0x8146 || code == 0x8175 || code == 0xa2) return true;
        }
        // Byte offsets in the decoded page are independent of reveal speed.
        // Arabic game sprites already carry visual order and joining positions.
        const auto n = run.logical++;
        const auto &page = *cache.page;
        // The source can contain an unrecognized alias. Even when there is
        // no decoded paragraph, both styles need their own native line origin.
        if (!run.body || run.row != row) {
            run.body = true;
            run.row = row;
            run.shift = creditRow ? run.first - c.x : 0;
            run.shiftDx = creditRow ? run.firstDx - c.otherDx : 0;
        }
        c.tabX = c.x + run.shift;
        c.tabY = c.y + rim::body_drop;
        c.tabW = c.w;
        c.tabH = c.h;
        c.otherTabX = c.tabX + c.otherDx + run.shiftDx;
        c.otherTabY = c.tabY;
        c.otherTabW = c.tabW;
        if (page.script != typography::Script::arabic && n < cache.result.glyphs.size()) c.logical = n;
        if (c.logical != ~0u && !cache.result.overflow && cache.result.lines <= 3) {
            auto pos = page.position(cache.result.glyphs[n], c.w);
            c.tabX = pos.x + (shadow ? tab.sx * 2 : 0);
            c.tabY = pos.y + (shadow ? 2 : 0);
        }
        return true;
    }
    bool typeset(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end, float &y,
                 float &bottom) {
        const float h = bottom - y;
        const unsigned idx = (r[25] - firstMask) / 4096;
        float shift = 0;
        if (wordSpace(r, v, frame, clip, x, end - x, y, h, idx, shift)) {
            end = x;
            return false;
        }
        x += shift;
        end += shift;
        const bool positioned =
            (idx < codes.size() && partyStat(r, v, clip, codes[idx], x, end, y, bottom)) ||
            (idx < figures.size() && idx < latin.size() && compact(r, v, frame, clip, x, end, y, bottom, idx));
        if (!positioned && idx < arabicWidths.size() && arabicWidths[idx] > 0) {
            end = x + (end - x) * arabicWidths[idx];
            // The shared em includes space for hamza above and dots below.
            // Expand into the line leading without moving the text origin.
            y -= h * .1f;
            bottom += h * .06f;
        } else if (!positioned) {
            place(r, v, frame, clip, x, end, y, h);
            button(r, v, frame, clip, x, end, y, h);
        }
        const auto font = typography::style.load();
        const auto other = typography::cycle(font, 1);
        const bool record = y >= 290 && v.r > 48 && journey::talking;
        float dx = 0;
        float bitmapScale = 1.f;
        if (figures.empty() && idx < latin.size() && r[25] == firstMask + idx * 4096) {
            float ox = x, right = end, oy = y, base = bottom;
            if (record && h == 23) {
                // Only dialogue reads or rewrites word 25 for this sprite size.
                const unsigned saved = r[25];
                dialogue(r, v, frame, clip, ox, right, oy, base, other);
                r[25] = saved;
            }
            bitmapScale = dialogue(r, v, frame, clip, x, end, y, bottom, font);
            if (record && h == 23) dx = ox - x;
        }
        if (japanese && idx < codes.size()) {
            japaneseLine(clip, codes[idx], x, end, h);
            float ox = x, right = end;
            if (record) japaneseSpacing(v, idx, frame, clip, ox, right, y, h, other);
            japaneseSpacing(v, idx, frame, clip, x, end, y, h, font);
            if (record) dx = ox - x;
        }
        const unsigned resolved = (r[25] - firstMask) / 4096;
        journey::Letter letter{x, y, end - x, bottom - y, resolved};
        letter.bitmapScale = bitmapScale;
        letter.captured = font;
        letter.otherDx = dx;
        const bool shadow = v.r < 64 && v.g < 64 && v.b < 64;
        const int top = (clip >> 32) & 2047;
        const int left = clip & 2047;
        const int span = int((clip >> 16) & 2047) + 1 - left;
        const bool log = h == 19 && battleRow(top, span);
        const bool dialogueRow = (h == 23 || h == 22.75f) && top >= 280 && (span == 372 || span == 496);
        if (log || dialogueRow) {
            const float inset = (log ? 48 : 24) * (span / 496.f);
            letter.battle = log;
            letter.anchor = left + inset;
            letter.extent = span - 2 * inset;
            if (!arabicWidths.empty()) {
                letter.anchor += letter.extent;
                letter.extent = -letter.extent;
            }
        }
        const bool onPage = tab.frame == frame && cache.page && top == int(tab.top) + 8 &&
                            (y >= tab.top || (tab.label.nativeRows && bottom > top)) && y < tab.top + 80;
        if (onPage && cache.page->script != typography::Script::arabic)
            letter.inlineLogical = tab.inlineIndex[shadow]++;
        bool placed = idx < codes.size() && credit(v, frame, clip, codes[idx], letter);
        if (y >= 290 && v.r > 48 && journey::talking) journey::append(letter, frame);
        const bool attached = placed && journey::speakerBox;
        if (attached) {
            letter.x = letter.tabX;
            letter.y = letter.tabY;
            letter.w = letter.tabW;
            letter.h = letter.tabH;
        }
        const float requested = typography::FontSize::factor();
        const float size = onPage && !(attached && letter.name)
                               ? typography::BodySize::scale(cache.page->script, requested, tab.sx)
                               : requested;
        if (size != 1.f && (onPage || letter.extent))
            letter.resize(onPage ? cache.page.get() : nullptr, attached ? cache.result : cache.inlineResult,
                          attached, size, shadow ? 2.f : 0.f);
        // Native menu text has fixed cells. Preserve number columns,
        // cursor anchors and the endpoint of each joined Arabic tile.
        if (size != 1.f && h == 19.9375f && bitmapScale == 1.f && !positioned &&
            idx < codes.size() && codes[idx] >= 0x8100 && codes[idx] < 0xe400) {
            const float fit = std::min(size, 1.05f);
            typography::LatinBitmap::scale(fit, letter.x, letter.y, letter.w, letter.h);
        }
        if (attached || size != 1.f) {
            x = letter.x;
            y = letter.y;
            end = x + letter.w;
            bottom = y + letter.h;
        }
        if (font == typography::ds && resolved < dsOffsets.size() && dsOffsets[resolved]) {
            r[25] = typography::alternate | dsOffsets[resolved];
            if (bitmapScale != 1.f) {
                // The 14-dot Latin masks centre odd-width glyphs on a half
                // cell. Pass that phase to the 1x sampler, outside history.
                const bool menu = (italianMenus && h == 19.9375f) ||
                                  (tacticsEnglish && top == 67 && (span == 108 || span == 144));
                if (resolved < dsSteps.size() && (log || menu)) {
                    const int columns = int(std::round(dsSteps[resolved] * 14.f / 18.f)) - 1;
                    r[25] |= 0x40000000u;
                    if (columns & 1) r[25] |= 0x20000000u;
                }
                float width = end - x, height = bottom - y;
                typography::LatinBitmap::scale(bitmapScale, x, y, width, height);
                end = x + width;
                bottom = y + height;
            }
        }
        // The scrolling body moves down by body_drop. Move its upper clip
        // with it so the outgoing row cannot cross the name's descenders.
        if (attached && tab.label.nativeRows && !letter.name) r[26] = 2;
        return attached && (!tab.label.nativeRows || letter.name);
    }
    void begin(unsigned bp, unsigned psm, unsigned x, unsigned y, unsigned w, unsigned total) {
        if (bp != 0x3f6c || ink.empty()) return;
        used = cached = want = 0;
        if (psm == 20 && !x && !y && (((w == 20 || w == 24) && total == w * w) || (korean && w == 16 && total == 320)))
            want = total / 2;
    }
    void upload(const uint8_t *data, size_t bytes) {
        if (used >= want) return;
        auto part = std::min(want - used, bytes);
        std::memcpy(tile + used, data, part);
        used += part;
        if (used == want) {
            auto it = ink.find(std::string(reinterpret_cast<const char *>(tile), want));
            if (it != ink.end()) cached = it->second;
        }
    }
    void mark(uint32_t *r, uint64_t tex, uint64_t attr, const Vertex *v) {
        // The battle wipe is made of 8x8 moving tiles from the last field.
        if (!ink.empty() && tex == 0x2000010664023000ULL && (attr & 0x7ff) == 0x156 && v[0].z >= 0xffff00 &&
            v[0].z <= 0xffffff && v[1].x == v[0].x + 128 && v[1].y == v[0].y + 128) {
            r[1] |= 0x4000u << 16;
            return;
        }
        if (ink.empty() || (attr & 0x350) != 0x150 || v[0].z < 0xffff00 || v[0].z > 0xffffbd || v[1].z != v[0].z ||
            v[1].x <= v[0].x || v[1].y <= v[0].y)
            return;
        const unsigned bp = tex & 16383, fmt = tex >> 20 & 63, size = tex >> 26 & 255;
        unsigned u = v[0].u, y = v[0].v;
        unsigned id = 0;
        if (bp == 0x3f6c && fmt == 20 && size == 0x55 && u == 8 && y == 8) {
            if (!cached) {
                if (journey::playing && journey::talking && want && want == used &&
                    std::any_of(tile, tile + used, [](unsigned char c) { return c != 0; }))
                    journey::useImage();
                ++misses;
                return;
            }
            id = 16;
            r[25] = cached;
            glyphs++;
        } else if (bp == 0x3f38 && fmt == 20 && size == 0x67 && u % 256 == 8 && y % 256 == 8 && v[1].u == u + 240 &&
                   v[1].v == y + 240) {
            unsigned i = u / 256, j = y / 256;
            if (i < 3 && j < 3 && !(i == 1 && j == 1)) id = 1 + i + j * 3;
            if (i == 3 && j < 3) id = 10 + j;
            if (i == 0 && j == 3) id = 13;
            edges += !!id;
        } else if (bp == 0x3f48 && fmt == 19 && size == 0x57 && u == 264 && y == 8 && v[1].u == 504 &&
                   v[1].v == 504) {
            id = 14;
        }
        if (id) r[1] |= (0x8000u + id) << 16;
    }
    ~Ui() {
        if (verbose && titleSamples) fprintf(stderr, "[ui-hd] %d title blocks\n", titleSamples);
        if (verbose)
            fprintf(stderr, "[ui-hd] glyph passes %u frame/cursor pieces %u glyph fallback %u\n", glyphs, edges,
                    misses);
    }
};
inline Ui ui;
} // namespace ps2::gs::gpu::skin
