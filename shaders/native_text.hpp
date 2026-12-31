#pragma once
#include "gpu.hpp"
#include "../../pc/prompts.hpp"
#include "../../pc/journal.hpp"
#include "../../pc/window_profile.hpp"
#include "../../pc/font_catalog.hpp"
#include "ps2/os.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <unordered_map>
namespace ps2::gs::gpu::skin {
// The GS supplies positioned sprites for fixed menu columns, status
// figures and prompts. Keep those signatures on the native side.
struct NativeText {
    struct Metric {
        float advance;
        uint32_t menu;
    };
    struct Row {
        uint64_t frame, clip;
        unsigned z;
        float x, y, next;
    };
    // Synchronous rendering has no queued present counter. Use the GS
    // draw boundary for both paths so history records just one text pass.
    uint64_t drawSerial = 1;
    Row rows[2]{};
    unsigned firstMask = 0;
    std::vector<unsigned> dsOffsets;
    std::vector<float> dsSteps;
    std::vector<typography::FontMetrics> japaneseMetrics;
    float advance(unsigned mask, float original) const {
        unsigned i = (mask - firstMask) / 4096;
        return typography::style == typography::ds && i < dsSteps.size() && dsSteps[i] ? dsSteps[i] : original;
    }

    std::vector<Metric> metrics;
    struct Latin {
        unsigned mask;
        float step, advance;
    };
    std::vector<Latin> latin;
    typography::FontMetrics latinMetrics(const Latin &g) const {
        unsigned i = (g.mask - firstMask) / 4096;
        return {g.advance, i < dsSteps.size() ? dsSteps[i] : 0.f};
    }
    float advanceOf(const Latin &g) const { return latinMetrics(g).at(typography::style); }
    // English punctuation aliases share codes with small kana. In a
    // transferred name the game still advances a full cell for each kana.
    std::vector<unsigned> kana;
    bool italianMenus = false;
    struct NameRun {
        Row row{};
        unsigned kana = 0;
        bool latin = false;
        float shift = 0;
    } names[2]{};
    bool wordSpace(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float x, float width, float y,
                   float h, unsigned idx, float &shift) {
        if (idx >= kana.size()) return false;
        auto &run = names[v.r < 64 && v.g < 64 && v.b < 64];
        auto &prev = run.row;
        const bool same = prev.clip == clip && prev.frame == frame && prev.z == v.z && prev.y == y;
        const unsigned code = codes[idx];
        // The optional kana bank fills an otherwise empty slot also used
        // between English words. A small tsu in a name keeps its full cell.
        const float scale = width == 11.25f ? .75f : width == 15.f ? 1.f : 0.f;
        // Bottega Pixel borrows kana slots for accents. A name from a
        // Japanese save can mix both alphabets. Recover its full cells
        // even when the patch gives an alias only a Latin half-cell.
        const bool italian = italianMenus && scale && (h == 19 || h == 19.9375f);
        const float gap = x - prev.x;
        const bool half = italian && (gap == 8 * scale || gap == 9 * scale);
        const bool adjacent = same && run.kana && (prev.next == x || half || (italian && gap == 17 * scale));
        const bool space = code == 0x8362 && h == 19 && scale && same &&
                           ((run.latin && gap > 0 && gap <= 12 * scale) ||
                            (italian && adjacent && run.kana == 4));
        const bool katakana = code >= 0x8340 && code <= 0x8396;
        const bool hiragana = italian && code >= 0x829f && code <= 0x82f1;
        const bool name = scale && !space && (katakana || hiragana) &&
                          (!kana[idx] || adjacent || (italian && code == 0x8341));
        if (name && kana[idx]) r[25] = kana[idx];
        run.kana = name ? (adjacent ? run.kana + 1 : 1) : 0;
        run.shift = name && adjacent ? run.shift + (half ? 16 * scale - gap : 0) : 0;
        shift = run.shift;
        run.latin = !name && ((code >= 0x824f && code <= 0x8258) || (code >= 0x8260 && code <= 0x8279) ||
                              (code >= 0x8281 && code <= 0x829a) || (italian && code >= 0x82da && code <= 0x82f1));
        prev = {frame, clip, v.z, x, y, x + 16 * scale};
        return space;
    }
    bool battleRow(int top, int span) const {
        return ((top >= 340 && top <= 344) || (italianMenus && top == 316)) && (span == 372 || span == 496);
    }
    struct Pen {
        Row row;
        float step;
    } pens[typography::count][2]{};

    static constexpr float battleAspect = 512.f * 3 / (444 * 4);
    // English dialogue uses proportional source positions, including a
    // nearly full letter for each blank. Recover word boundaries from
    // those positions, but keep line breaks and the text reveal in game.
    // Return the bitmap scale for the live window and history. Place the
    // original cell first so both faces share the same row and tab anchors.
    float dialogue(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end, float &y,
                   float &bottom, typography::Style font = typography::style.load()) {
        const unsigned idx = (r[25] - firstMask) / 4096;
        const float width = end - x;
        if (italianMenus && idx < latin.size() && italianLabel(r, v, frame, clip, x, end, y, bottom, idx, font))
            return typography::LatinBitmap::command;
        if (commandSize && idx < latin.size() && commandLabel(r, v, frame, clip, x, end, y, bottom, idx))
            return typography::LatinBitmap::command;
        if (idx >= latin.size() || !latin[idx].step) return 1.f;
        const int top = (clip >> 32) & 2047;
        const int span = int((clip >> 16) & 2047) + 1 - int(clip & 2047);
        // The battle log uses compact cells on the wide message scissor.
        // Use one em for the entire line, including values inserted by the
        // game. Keep the two-pixel shake and the original reveal positions.
        const bool battle = bottom - y == 19.f && (width == 11.25f || width == 15.f) && battleRow(top, span);
        const bool field = bottom - y == 23.f && (width == 15.75f || width == 21.0625f) && top >= 280 && span > 360;
        if (!battle && !field) return 1.f;
        const float zoom = battle ? typography::LatinBitmap::battle : typography::LatinBitmap::dialogue;
        const float scale = (width == 15.75f || width == 11.25f) ? .75f : 1.f;
        const auto &letter = latin[idx];
        auto &pen = pens[font][v.r < 64 && v.g < 64 && v.b < 64];
        auto &prev = pen.row;
        const float gap = (x - prev.x) / scale - pen.step;
        float start = x;
        const bool continues = prev.frame == frame && prev.clip == clip && prev.z == v.z && prev.y == y &&
                               x > prev.x && gap >= -2 && gap <= 23;
        // Italian articles and enemy suffixes use a six-unit word gap.
        const bool word = gap >= (battle && italianMenus ? 6 : 8);
        if (continues) {
            const typography::TextStyle face{typography::Script::latin, dsOffsets.empty() ? typography::hd : font};
            const float space =
                battle ? (face.font == typography::ds ? typography::LatinBitmap::space(20.25f * battleAspect * zoom)
                                                      : 5.f) : face.space();
            const float tracking = battle && face.font == typography::ds ? typography::LatinBitmap::tracking : 0.f;
            start = prev.next + (word ? space : tracking) * scale;
        }
        // A name from the save can be in kana even in an English sentence.
        // Keep its own glyph and bearing, but continue the proportional pen.
        if (!letter.mask) {
            if (!continues) return 1.f;
            start = std::min(start, x);
            prev = {frame, clip, v.z, x, y, start + letter.step * scale};
            pen.step = letter.step;
            x = start;
            end = start + width;
            return 1.f;
        }
        // The 512 by 444 game grid is presented at 4:3 even inside the
        // wide HUD. A square battle mask needs narrower source pixels.
        const float size = battle ? 20.25f * battleAspect : 24.f;
        auto metric = latinMetrics(letter);
        metric.bitmap *= zoom;
        const float advance = metric.at(font) * (size / 18.f) * scale;
        // Preserve the original line budget on exceptionally wide runs.
        // Compact battle text gives W and i the same source advance.
        // Clamping the pen after W draws the i over its right stem. Keep
        // the extra bearing until a word gap can absorb it.
        if (!battle || (word && font != typography::ds)) start = std::min(start, x + 2 * scale);
        prev = {frame, clip, v.z, x, y, start + advance};
        pen.step = letter.step;
        x = typography::WindowLayout::centered(start, size * scale, advance);
        end = x + size * scale;
        const float pad = battle ? .625f : 2.f;
        y -= pad;
        bottom += pad;
        r[25] = letter.mask;
        return zoom;
    }

    // Small command windows advance by a full Japanese cell even when
    // the label is Latin. Keep the grid and cursor anchors, and measure
    // each word in the same proportional face as the dialogue.
    float commandSize = 0;
    bool translatedMenus = false;
    bool tacticsEnglish = false;
    Row commandRows[2]{};
    // Bottega Pixel draws Latin labels on an eight-unit grid. Use the
    // dialogue face inside each run, retaining native tabs, figures, price
    // columns and separators. A single omitted cell is a word boundary.
    bool italianLabel(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end,
                      float &y, float &bottom, unsigned idx, typography::Style font) {
        const float width = end - x;
        if (bottom - y != 19.9375f || (width != 11.25f && width != 15.f)) return false;
        const auto &letter = latin[idx];
        const unsigned code = codes[idx];
        const bool shadow = v.r < 64 && v.g < 64 && v.b < 64;
        auto &prev = commandRows[shadow];
        if (!letter.mask || code == 0x8383) {
            prev = {};
            return false;
        }
        const bool bitmap = font == typography::ds && !dsOffsets.empty();
        const bool digit = code >= 0x824f && code <= 0x8258;
        const float scale = width / 15.f;
        const float left = float(clip & 2047) + (shadow ? 1.5f * scale : 0);
        const int span = int(((clip >> 16 & 2047) + 1 - (clip & 2047)) / scale);
        const int top = int(clip >> 32 & 2047);
        const float local = (x - left) / scale;
        const bool stats = span == 176 && top == 62 && left >= 256;
        const bool list = span == 176 || span == 192;
        const float size = std::min(1.03f, typography::WindowLayout::commandScale());
        const float height = (bitmap ? 19.2f : list ? 18.25f : 19.f) * size;
        auto metric = latinMetrics(letter);
        metric.bitmap *= typography::LatinBitmap::command;
        const float em = height * battleAspect;
        const float step = metric.at(font) * em / 18.f;
        float pen = x;
        if (digit) {
            // Preserve the centre of every numeric cell, including prices,
            // count and current/max stats. Never carry its pen into a label.
            pen += (8.f - step) * .5f * scale;
            prev = {};
        } else {
            const float gap = (x - prev.x) / scale;
            const bool same = prev.frame == frame && prev.clip == clip && prev.z == v.z && prev.y == y;
            if (stats && code == 0x8146 && local == 128) {
                pen = left + 122 * scale;
            } else if (same && (gap == 8 || gap == 16)) {
                const float tracking = bitmap ? typography::LatinBitmap::tracking : .2f;
                pen = prev.next + (gap == 16 ? 5.5f : tracking) * scale;
            } else if (stats && local < 128) {
                pen = left + 24 * scale;
            } else if (span == 176 && local == 20) {
                pen += 4 * scale; // clear the separate E in compact equipment rows
            }
            prev = {frame, clip, v.z, x, y, pen + step * scale};
        }
        x = typography::WindowLayout::centered(pen, em * scale, step * scale);
        end = x + em * scale;
        y += (20.f - height) * .5f;
        bottom = y + height;
        r[25] = letter.mask;
        return true;
    }

    // The field tactics panel has a centred heading and a separate
    // cursor gutter. Its English disc uses 8-unit cells, the Japanese
    // disc uses 16. Both use the same proportional face once translated.
    bool tacticsLabel(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end,
                      float &y, float &bottom, unsigned idx, float scale, float offset) {
        const float row = y - 67.f - offset;
        const bool heading = row == 1;
        if (!heading && (row < 24 || row > 156 || std::fmod(row - 24, 22.f) != 0)) return false;
        if (!latin[idx].mask) return false;
        const auto font = typography::style.load();
        const bool bitmap = font == typography::ds && !dsOffsets.empty();
        const float height = (bitmap ? 19.2f : 20.f) * typography::WindowLayout::commandScale();
        const float em = height * battleAspect;
        const float tracking = bitmap ? typography::LatinBitmap::tracking : .2f;
        auto advance = [&](const Latin &glyph) {
            auto metric = latinMetrics(glyph);
            metric.bitmap *= typography::LatinBitmap::command;
            return metric.at(font) * em / 18.f;
        };
        const float left = float(clip & 2047) + offset * scale;
        auto &prev = commandRows[offset != 0];
        const float gap = (x - prev.x) / scale;
        const float cell = translatedMenus ? 16.f : 8.f;
        const bool same = prev.frame == frame && prev.z == v.z && prev.clip == clip &&
                          prev.y == y && gap > 0 && gap <= cell * 2.5f;
        float pen = 32.f;
        if (same) {
            pen = prev.next + (gap > 1.5f * cell ? 6.f : tracking);
        } else if (heading) {
            const std::string_view title = translatedMenus ? "Plan" : "Tactics";
            float length = 0;
            for (char ch : title) {
                auto it = dialogueCells.find(ch + (ch >= 'a' ? 0x8220 : 0x821f));
                if (it == dialogueCells.end() || it->second.index >= latin.size()) return false;
                length += advance(latin[it->second.index]) + tracking;
            }
            pen = (144.f - length + tracking) * .5f;
        }
        const float step = advance(latin[idx]);
        prev = {frame, clip, v.z, x, y, pen + step};
        x = left + typography::WindowLayout::centered(pen, em, step) * scale;
        end = x + em * scale;
        y += (20.f - height) * .5f;
        bottom = y + height;
        r[25] = latin[idx].mask;
        return true;
    }
    // When the command window closes the GS extends the enemy scissor
    // downwards for two draws. The text and its other three edges stay
    // put. Only carry a known plate through that short transition.
    struct Plate {
        uint64_t edges{}, frame{};
        unsigned depth{};
    } plates[8]{};
    bool enemyPlate(uint64_t frame, uint64_t clip, unsigned depth, int height) {
        const auto edges = clip & 0x0000ffffffffffffull;
        auto *oldest = &plates[0];
        for (auto &plate : plates) {
            if (plate.edges == edges && plate.depth == depth) {
                if (height == 26) plate.frame = frame;
                return height >= 26 && frame - plate.frame <= 4;
            }
            if (plate.frame < oldest->frame) oldest = &plate;
        }
        if (height != 26) return false;
        *oldest = {edges, frame, depth};
        return true;
    }
    bool commandLabel(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end, float &y,
                      float &bottom, unsigned idx) {
        const float width = end - x;
        if (bottom - y != 19.9375f || (width != 11.25f && width != 15.f)) return false;
        const float scale = width / 15.f;
        const int w = int(((clip >> 16 & 2047) + 1 - (clip & 2047)) / scale);
        const int top = int(clip >> 32 & 2047);
        const bool grid = (w == 192 && top == 22) || (w == 208 && (top == 386 || top == 361));
        const bool shadow = v.r == 40 && v.g == 40 && v.b == 40;
        const float offset = shadow ? 1.5f : 0.f;
        if (tacticsEnglish && w == 144 && top == 67 &&
            tacticsLabel(r, v, frame, clip, x, end, y, bottom, idx, scale, offset))
            return true;
        // The translated enemy plate budgets eight units per byte (rounded
        // to pairs), but emits a 16-unit sprite cell for each Latin letter.
        // Recover the cell number, including spaces and the group count.
        const int height = int(clip >> 48 & 2047) + 1 - top;
        if (translatedMenus && y == top + offset && top < 260 && w >= 48 && w <= 257 &&
            w % 16 <= 1 && latin[idx].mask && enemyPlate(frame, clip, v.z, height)) {
            // A wide scissor can gain a pixel when its two ends are rounded.
            const int span = w / 16 * 16;
            const int cells = (span - 32) / 8;
            const float left = float(clip & 2047) + offset * scale;
            const int column = int(std::floor(((x - left) / scale - 8) / 16));
            if (column < 0 || column >= cells) return false;
            const float pitch = std::min(10.5f, (span - 18.f) / cells);
            const float size = 18.f * typography::WindowLayout::commandScale();
            const float em = size * battleAspect;
            const float advance = latinMetrics(latin[idx]).at(typography::style) * em / 18.f;
            const float fit = std::min(1.f, pitch / std::max(advance, 1.f));
            const float center = (span + (2 * column + 1 - cells) * pitch) * .5f;
            x = left + (center - em * fit * .5f) * scale;
            end = x + em * fit * scale;
            y += (20.f - size) * .5f;
            bottom = y + size + 1.f;
            r[25] = latin[idx].mask;
            return true;
        }
        // Choice lists use a cursor gutter, then 16-unit cells on 22-unit
        // rows. Match the row geometry even when another window moves it.
        const float row = y - top - (shadow ? 1.5f : 0.f) - 2.f;
        const bool choice = translatedMenus && w >= 96 && w <= 192 && w % 16 == 0 &&
                            row >= 0 && std::fmod(row, 22.f) == 0;
        if (!grid && !choice) return false;
        const auto &letter = latin[idx];
        if (!letter.mask) return false;
        auto &prev = commandRows[shadow];
        const float gap = (x - prev.x) / scale;
        const bool continued =
            prev.frame == frame && prev.z == v.z && prev.clip == clip && prev.y == y && gap > 0 && gap <= 21;
        const float origin = (clip & 2047) + (shadow ? (grid ? 1.125f : 1.5f) : 0.f) * scale;
        const float cell = w == 192 ? 80.f : 96.f;
        const float local = (x - origin) / scale;
        if (!grid && !continued && (local < 31 || local > 38)) return false;
        const float anchor = grid && local > cell ? cell + 32.f : 32.f;
        const float start = continued ? prev.next : origin + anchor * scale;
        const float size = 18.f * commandSize * typography::WindowLayout::commandScale();
        const float cellWidth = w == 208 ? (size + 1.f) * battleAspect : size;
        auto metric = latinMetrics(letter);
        metric.bitmap *= typography::LatinBitmap::command;
        const float advance = metric.at(typography::style) * (cellWidth / 18.f) * scale;
        prev = {frame, clip, v.z, x, y, start + advance};
        x = typography::WindowLayout::centered(start, cellWidth * scale, advance);
        end = x + cellWidth * scale;
        y += (20.f - size) * .5f;
        bottom = y + size + 1.f;
        r[25] = letter.mask;
        return true;
    }

    // The Japanese disc uses three full-width cells for HP and MP, even
    // with translated labels. Other discs supply their own column metrics.
    // Select the tabular face only in these rows, never in names or prose.
    struct StatGlyph {
        unsigned mask;
        float width;
    } stats[13]{};
    static constexpr unsigned statCode(unsigned i) {
        return i < 10 ? 0x824f + i : i == 10 ? 0x8267 : i == 11 ? 0x826c : 0x1004;
    }
    bool partyStat(uint32_t *r, const Vertex &v, uint64_t clip, unsigned code, float &x, float &end, float &y,
                   float &bottom) const {
        if (!stats[12].mask) return false;
        const float w = end - x;
        const float scale = (w == 11.25f || w == 11.4375f) ? .75f : 1.f;
        if (scale == 1.f && w != 15.f && w != 15.3125f) return false;
        const int width = int((((clip >> 16 & 2047) + 1) - (clip & 2047)) / scale);
        const int top = (clip >> 32) & 2047;
        const int height = int(clip >> 48 & 2047) + 1 - top;
        const float shadow = v.r == 40 && v.g == 40 && v.b == 40 ? 1.5f : 0.f;
        const float dy = y - top - shadow;
        const bool card =
            width == 96 && height == 90 && top >= 228 && top <= 292 && (dy == 21 || dy == 42 || dy == 63);
        const bool strip = width >= 96 && width <= 336 && (width - 16) % 80 == 0 && top == 334 &&
                           (dy == 24 || dy == 46 || dy == 68);
        if (!card && !strip) return false;
        const float left = float(clip & 2047) + shadow * scale;
        const float dx = (x - left) / scale;
        const float offset = strip ? int((dx - 8) / 80) * 80.f : 0.f;
        const float local = dx - offset;
        const bool level = dy == 63 || dy == 68;
        unsigned id;
        float center;
        if (level && code == 0x8146) {
            x = end;
            return true;
        }
        if (code >= 0x824f && code <= 0x8258) {
            id = code - 0x824f;
            if (local < 30 || local > 72) return false;
            const int column = int((local - 27) / 16);
            center = 49.f + column * 10.f;
        } else if (code == 0x8267 || code == 0x826c || (level && code == 0x1004)) {
            id = code == 0x8267 ? 10 : code == 0x826c ? 11 : 12;
            center = 25.f;
        } else
            return false;
        const auto glyph = stats[id];
        if (!glyph.mask) return false;
        const float size = glyph.width * 1.125f;
        x = left + (offset + center - size * .5f) * scale;
        end = x + size * scale;
        y -= 1.25f;
        bottom = y + 22.5f;
        r[25] = glyph.mask;
        return true;
    }

    // The Arabic disc mixes two sets of digits with different bearings.
    // Use the same baseline for both sets, without reflowing Arabic runs.
    struct Figure {
        unsigned code;
        float width;
    };
    std::vector<Figure> figures;
    std::vector<float> arabicWidths;

    // The Arabic menus also contain Latin labels and item names. Use the
    // proportional outlines with their original bearings and a common baseline.
    // The disc cells include shadows, which make narrow letters look like blocks
    // when used as the measure of a new outline.
    struct MenuRun {
        Row row{};
        unsigned code = 0;
    } menuRuns[2]{};
    bool compact(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end, float &y,
                 float &bottom, unsigned idx) {
        const float width = end - x;
        if ((width != 17.25f && width != 23.f) || bottom - y != 19.9375f) return false;
        const bool shadow = v.r == 40 && v.g == 40 && v.b == 40;
        const float scale = width / 23.f;
        const float left = float(clip & 2047) + (shadow ? 1.5f * scale : 0.f);
        const int w = int((int((clip >> 16) & 2047) - int(clip & 2047) + 1) / scale);
        const int h = int((clip >> 48) & 2047) - int((clip >> 32) & 2047) + 1;
        const float dx = (x - left) / scale;
        const float dy = y - float((clip >> 32) & 2047) - (shadow ? 1.5f : 0.f);
        auto &run = menuRuns[shadow];
        auto &prev = run.row;
        const float gap = (x - prev.x) / scale;
        const bool adjacent =
            prev.frame == frame && prev.z == v.z && prev.clip == clip && prev.y == y && gap > 0 && gap <= 27;
        const unsigned code = codes[idx];
        const auto &letter = latin[idx];
        const bool digit = figures[idx].code >= 0x824f && figures[idx].code <= 0x8258;
        // The scissor bottom moves during menu transitions. Use the anchored
        // top and row positions, not the animated height, for these panels.
        const bool stats = w == 176 && (clip & 2047) >= 256 && ((clip >> 32) & 2047) == 62;
        const bool gold = w == 128 && dy == -1;
        const bool profile = w == 176 && (clip & 2047) < 256 && ((clip >> 32) & 2047) == 62;

        // A name from a transferred log can appear inside an Arabic sentence.
        // Preserve its original characters, leaving room above the baseline.
        if (profile && dy == 24 && code >= 0x82a0 && code <= 0x9872) {
            x += width * .06f;
            end -= width * .06f;
            y += 1.5f;
            bottom -= 1.f;
            return true;
        }
        // A two-member party strip and the profile share the same clip size.
        // Only the profile spells out LV, the strip uses one icon.
        const bool level = profile && dy == 68 && (code == 0x826b || adjacent);
        if (!stats && !gold && !level) {
            // Item names also appear in inventory, shop and equip lists. Do
            // not reflow numbers, button prompts or the fixed HP/MP columns.
            if (!letter.mask || code == 0x8146 || (h == 90 && w == 96) ||
                (h == 98 && w >= 96 && (w - 16) % 80 == 0) ||
                (code == 0x828f && prompts::active(prompts::slots, frame)))
                return false;
        }
        if (stats && code >= 0xe400 && dx >= 54) {
            // Shift the entire joined run together, including its shadow.
            x += 13.f * scale;
            end += 13.f * scale;
            return false;
        }
        if (!letter.mask && !digit) return false;
        const float advance = digit ? 8.75f : advanceOf(letter) * .93f;
        float start = dx;
        if (stats) {
            // Reserve five columns for experience. Longer values can move
            // the separator and label as a pair without losing any digits.
            if (digit) {
                if (adjacent)
                    start = prev.next;
                else if (dy == 200)
                    start = 10.f;
                else
                    start = 27.5f + (dx < 16 ? 0 : dx < 32 ? 1 : 2) * advance;
            } else if (code == 0x8146) {
                start = adjacent ? std::max(58.f, prev.next + 4.f) : 58.f;
            } else if (adjacent) {
                start = prev.next + (run.code == 0x8146 ? 8.f : 0.f);
            }
        } else if (gold) {
            if (adjacent) start = prev.next + (digit ? 0.f : 4.f);
        } else if (level) {
            start = code == 0x826b ? 66.f : prev.next + (run.code == 0x8275 ? 6.f : 0.f);
        } else {
            // A single-byte E is a separate equipment marker. Keep its
            // gutter and the first cell of each name anchored to the list.
            if (adjacent && run.code != 'E') start = std::min(dx + 2.f, prev.next + (gap >= 17 ? 5.f : 0.f));
            if (adjacent && run.code == 'E' && dx >= 24 && dx <= 38) start = w == 192 ? 26.f : 34.f;
        }
        run.code = code;
        prev = {frame, clip, v.z, x, y, start + advance};
        const float cell = digit ? figures[idx].width : 16.5f;
        x = left + (start + (advance - cell) * .5f) * scale;
        end = x + cell * scale;
        if (!digit) {
            y += 2.25f;
            bottom = y + 18.f;
            r[25] = letter.mask;
        }
        return true;
    }

    struct VolumeRow {
        uint64_t frame, clip;
        float top;
    } volume[2][2]{};

    void alignFigure(Figure f, uint64_t frame, uint64_t clip, bool shadow, float &x, float &end, float y) {
        if (!f.code) return;
        // Work in the original UI grid. Both wide layouts scale horizontal
        // coordinates by 3/4, including the shadow but not the clip rounding.
        const bool cursor = f.code == 0x1008;
        const bool symbol = cursor || f.code == 0x1004;
        const float width = end - x;
        const float scale = width == (symbol ? 11.4375f : 17.25f) ? .75f : 1.f;
        if (scale == 1.f && width != (symbol ? 15.3125f : 23.f)) return;
        const float left = float(clip & 2047) + (shadow ? 1.5f * scale : 0.f);
        const float top = float((clip >> 32) & 2047) + (shadow ? 1.5f : 0.f);
        const int w = int((int((clip >> 16) & 2047) - int(clip & 2047) + 1) / scale);
        const int h = int((clip >> 48) & 2047) - int((clip >> 32) & 2047) + 1;
        const float dx = (x - left) / scale, dy = y - top;
        const bool digit = f.code >= 0x824f && f.code <= 0x8258;
        // Sound settings and the sell list share the same width and line
        // spacing. Only align a scale after its leading 1, never a price
        // or stack count. The title uses a slightly narrower sound window.
        if ((w == 272 || w == 273 || w == 288 || w == 289) && (dy == 24 || dy == 46) && dx >= 76 && dx <= 210 &&
            (cursor || (f.code >= 0x8250 && f.code <= 0x8254))) {
            auto &row = volume[shadow][dy == 46];
            if (f.code == 0x8250 && dx >= 88 && dx <= 110) row = {frame, clip, top};
            if (cursor || (row.frame == frame && row.clip == clip && row.top == top)) {
                const int column = cursor ? std::clamp(int((dx - 70) / 23), 0, 4) : int(f.code - 0x8250);
                const float origin = w < 280 ? 108.f : 119.f;
                x = left + (origin + column * 28.f - (cursor ? 20.f : f.width * .5f)) * scale;
                end = x + (cursor ? 10.5f : f.width) * scale;
                return;
            }
        }
        if (cursor) return;
        // Battle cards have individual clips. In the field, the party shares
        // a single strip. Keep units, tens and hundreds aligned across rows.
        const bool card = w == 96 && h == 90 && (dy == 21 || dy == 42 || dy == 63);
        const bool strip = w >= 96 && (w - 16) % 80 == 0 && h == 98 && (dy == 24 || dy == 46 || dy == 68);
        if (card || strip) {
            const float center = 48.f + (strip ? int((dx - 8) / 80) * 80.f : 0.f);
            const float relative = dx - center;
            if (digit && relative >= -13 && relative <= 16) {
                const int column = std::clamp(int((relative + 17.f) / 11.f), 0, 2);
                x = left + (center - 1.f + column * 9.25f - f.width * .5f) * scale;
            } else if (!digit && relative >= -26 && relative <= -15) {
                x = left + (center - 16.5f - f.width * .5f) * scale;
            }
        }
        end = x + f.width * scale;
    }
    // A message has a distinct cell height. Leave menu columns, HP, MP
    // and save timers in the fixed grid. Keep a separate pen for shadows.
    std::vector<unsigned> codes;
    unsigned caps[265]{};
    struct Line {
        uint64_t frame, clip;
        float y, last, start, shift;
        unsigned skip;
        bool shoulder;
        unsigned lastCode;
    } promptsLine[2]{};
    void button(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end, float y,
                float h) {
        const unsigned idx = (r[25] - firstMask) / 4096;
        if (!caps[256] || idx >= codes.size()) return;
        const unsigned c = codes[idx];
        const auto style = prompts::current.load(std::memory_order_relaxed);
        if (style == prompts::Device::playstation && !prompts::south) return;
        auto active = [&](unsigned i) { return prompts::active(i, frame); };
        auto &line = promptsLine[v.r < 64 && v.g < 64 && v.b < 64];
        const bool rtl = !figures.empty();
        const float distance = rtl ? line.last - x : x - line.last;
        if (line.frame != frame || line.clip != clip || line.y != y || distance <= 0 || distance > h * 2)
            line = {frame, clip, y, x, 0, 0, 0, false, 0};
        line.last = x;
        const unsigned previous = line.lastCode;
        line.lastCode = c;
        // Only in the inspection lesson, collapse the adjective referring to
        // the green PlayStation triangle. Keep the original text pacing.
        if (rtl && active(prompts::inspectRTL) && prompts::cap(prompts::triangle)) {
            // Arabic draws right to left. The color follows the button.
            if (c == 0x81a2) {
                line.start = x;
                line.skip = 1;
            } else if (line.skip) {
                if (c == 0xe7bf || c == 0xe4bf) {
                    line.shift = x - line.start + h * .56f;
                    line.skip = 0;
                } else {
                    end = x;
                    return;
                }
            }
        } else if (active(prompts::inspect) && prompts::cap(prompts::triangle)) {
            if (c == 0x8edf || c == 0x97ce || c == 0x88dc) {
                line.start = x;
                line.skip = 3;
            }
            if (line.skip) {
                --line.skip;
                end = x;
                return;
            }
            if (line.start && c == 0x81a2) {
                line.shift = x - line.start;
                line.start = 0;
            }
        }
        if (line.shoulder && (c == 0x8250 || c == '1')) {
            line.shoulder = false;
            end = x;
            return;
        }
        line.shoulder = false;
        x -= line.shift;
        end -= line.shift;
        prompts::Action action;
        const bool slotButton =
            (c == 'o' || c == 0x828f) && (previous == 's' || previous == 0x8293) && active(prompts::slots);
        switch (c) {
        case 0x817e:
            action = prompts::cross;
            break;
        case 'o':
        case 0x828f:
            if (!slotButton) return;
            action = prompts::circle;
            break;
        case 0x819b:
            action = prompts::circle;
            break;
        case 0x81a0:
            action = prompts::square;
            break;
        case 0x81a2:
            action = prompts::triangle;
            break;
        case 0x826b:
        case 'L':
            action = prompts::left;
            break;
        case 0x8271:
        case 'R':
            action = prompts::right;
            break;
        default:
            return;
        }
        const unsigned id = prompts::cap(action);
        if ((!active(action) && !slotButton) || !id || id >= std::size(caps) || !caps[id]) return;
        auto width = end - x;
        if (action == prompts::left || action == prompts::right) {
            line.shoulder = true;
            x += width * (rtl ? -.94f : .16f);
            end += width * (rtl ? -.16f : .94f);
        } else if (id >= 128 && id < 256) {
            const float extra = width * (id == 128 ? .9f : .55f);
            if (rtl)
                x -= extra;
            else
                end += extra;
            line.shift += rtl ? extra : -extra;
        } else if (active(prompts::inspect) && c == 0x81a2) {
            const float margin = width * .13f;
            x += margin;
            end += margin;
            line.shift -= 2 * margin;
        }
        r[25] = caps[id];
        r[1] = (r[1] & 0xffff) | (32784u << 16);
    }
    void place(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end, float y,
               float h) {
        if ((r[1] >> 16) != 32784u) return;
        const unsigned idx = (r[25] - firstMask) / 4096;
        if (idx < figures.size()) {
            alignFigure(figures[idx], frame, clip, v.r == 40 && v.g == 40 && v.b == 40, x, end, y);
            return;
        }
        if (idx >= metrics.size()) return;
        const float width = end - x;
        const bool wide = width == 15.625f || width == 11.375f;
        const bool dialog = (width == 15.625f || width == 20.875f) && h == 22.75f;
        const bool battle = (width == 11.375f || width == 15.1875f) && h == 19.f;
        const auto m = metrics[idx];
        if (!dialog && m.menu) r[1] += 1u << 16;
        if (!dialog && !battle) return;
        const float scale = wide ? 1.f : 4.f / 3.f;
        const float step = (dialog ? 18.f : 12.75f) * scale;
        const float advance = (dialog ? m.advance : m.advance * (12.5f / 15.25f)) * scale;
        Row &prev = rows[v.r == 32 && v.g == 32 && v.b == 32];
        const bool adjacent =
            prev.frame == frame && prev.z == v.z && prev.clip == clip && prev.y == y && prev.x + step == x;
        // The game centers short narration runs itself. Preserve their origin.
        float pen = adjacent ? prev.next : x;
        if (!adjacent && dialog && x > 128.f && x < 256.f && y < 300.f) pen += (256.f - x) * (1.f - 15.25f / 18.f);
        prev = {frame, clip, v.z, x, y, pen + advance};
        x = typography::WindowLayout::centered(pen, width, advance);
        end = x + width;
    }
    bool japanese = false, korean = false;
    struct JapanesePen {
        Row row{};
        unsigned index{};
    } japanesePens[typography::count][2]{};
    void japaneseSpacing(const Vertex &v, unsigned index, uint64_t frame, uint64_t clip, float &x, float &end,
                         float y, float h, typography::Style font) {
        if (index >= japaneseMetrics.size() || h != 23.f) return;
        const float scale = (end - x) < 16 ? .75f : 1.f;
        auto &pen = japanesePens[font][v.r < 64 && v.g < 64 && v.b < 64];
        const auto &prev = pen.row;
        float shift = 0;
        if (prev.frame == frame && prev.clip == clip && prev.y == y && prev.z == v.z && prev.x < x) {
            auto &prior = japaneseMetrics[pen.index];
            const typography::TextStyle style{typography::Script::japanese, font};
            float gap = (x - prev.x) / scale - prior.at(style.font);
            shift = prev.next;
            if (gap > 6 && gap < 18) shift += (style.wordGap(prior, japaneseMetrics[index]) - gap) * scale;
        }
        pen = {{frame, clip, v.z, x, y, shift}, index};
        x += shift;
        end += shift;
    }
    void japaneseLine(uint64_t clip, unsigned code, float &x, float &end, float h) const {
        const int left = clip & 2047, top = (clip >> 32) & 2047;
        const int span = int(clip >> 16 & 2047) + 1 - left;
        const float width = end - x;
        if (h != 23.f || (width != 15.75f && width != 21.0625f) || top < 280 || (span != 372 && span != 496))
            return;
        const float scale = span == 372 ? .75f : 1.f;
        // The opening corner occupies the right half of a square outline.
        // The game gives it only 12 of the 21 units before the next glyph.
        if (code == 0x8175) x -= 9.f * scale;
        // Scale from the text inset so continuation lines stay aligned and
        // a newly revealed letter never moves the preceding text.
        const float origin = left + 24.f * scale;
        x = origin + (x - origin) * .92f;
        end = x + width * .90f;
    }
    // Advance of the full-size dialogue cell before the HUD aspect transform.
    struct Cell {
        unsigned index;
        float step;
    };
    std::unordered_map<unsigned, Cell> dialogueCells;
};
} // namespace ps2::gs::gpu::skin
