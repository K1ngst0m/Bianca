#pragma once
#include "gpu.hpp"
#include "../../pc/prompts.hpp"
#include "../../pc/journal.hpp"
#include "ps2/os.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <unordered_map>
namespace ps2::gs::gpu::skin {
// Match uploads by their ink. All bank keys and outlines come from the local player.
// 128x128 coverage per outline. The first 14 identifiers are vector primitives.
struct Ui {
    std::unordered_map<std::string, unsigned> ink;
    unsigned char tile[288]{};
    size_t want = 0, used = 0;
    unsigned cached = 0;
    unsigned glyphs = 0, edges = 0, misses = 0;
    // Match an authored title block only when every decoded byte agrees.
    // Other video, cuts, and artwork are left in the standard upload.
    std::unordered_map<std::string, unsigned> credits;
    unsigned titleSamples = 0;
    void titles(const std::string &path, std::vector<uint32_t> &words) {
        std::ifstream movie(os::path(path + ".credits"), std::ios::binary);
        char magic[4];
        uint32_t count = 0;
        if (!movie.read(magic, 4) || std::memcmp(magic, "BCR1", 4) ||
            !movie.read(reinterpret_cast<char *>(&count), 4) || count > 4096)
            return;
        std::unordered_map<std::string, unsigned> out;
        std::vector<uint32_t> data(count * 1024);
        for (unsigned i = 0; i < count; i++) {
            std::string key(1028, 0);
            if (!movie.read(key.data(), 1028) ||
                !movie.read(reinterpret_cast<char *>(data.data() + 1024 * i), 4096))
                return;
            out.emplace(std::move(key), unsigned(words.size() / 1024) + i);
        }
        if (out.size() != count || movie.peek() != EOF || words.size() % 1024) return;
        credits.swap(out);
        words.insert(words.end(), data.begin(), data.end());
    }
    unsigned title(unsigned x, unsigned y, const void *data) {
        if (credits.empty()) return 0;
        uint32_t xy = x | ((y % 512) << 16);
        std::string k(reinterpret_cast<const char *>(&xy), 4);
        k.append(reinterpret_cast<const char *>(data), 1024);
        const auto hit = credits.find(k);
        if (hit == credits.end()) return 0;
        ++titleSamples;
        return hit->second << 8;
    }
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
    unsigned firstMask = 0, firstPixel = 0, pixelCount = 0;

    // Store both styles in one immutable GPU table. A switch changes the
    // offset in subsequent draw packets, never the underlying texture data.
    void pixelBank(std::vector<uint32_t> &words) {
        constexpr unsigned stride = sizeof(typography::Tile) / sizeof(uint32_t);
        static_assert(stride == 64);
        firstPixel = unsigned(words.size());
        pixelCount = (firstPixel - firstMask) / 4096;
        // Optional credit blocks follow on a 1024-word boundary.
        words.resize((words.size() + stride * pixelCount + 1023) & ~size_t(1023));
        for (unsigned i = 0; i < pixelCount; ++i) {
            auto *src = reinterpret_cast<const unsigned char *>(words.data() + firstMask + 4096 * i);
            auto tile = typography::raster<128>(src);
            std::memcpy(words.data() + firstPixel + stride * i, tile.data(), sizeof(tile));
        }
    }
    std::vector<Metric> metrics;
    struct Latin {
        unsigned mask;
        float step, advance;
    };
    std::vector<Latin> latin;
    // English punctuation aliases share codes with small kana. In a
    // transferred name the game still advances a full cell for each kana.
    std::vector<unsigned> kana;
    struct NameRun {
        Row row{};
        bool kana = false, latin = false;
    } names[2]{};
    bool wordSpace(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip,
                   float x, float width, float y, float h, unsigned idx) {
        if (idx >= kana.size()) return false;
        auto &run = names[v.r < 64 && v.g < 64 && v.b < 64];
        auto &prev = run.row;
        const bool same = prev.clip == clip && prev.frame == frame && prev.z == v.z && prev.y == y;
        const bool adjacent = same && run.kana && prev.next == x;
        const unsigned code = codes[idx];
        // The optional kana bank fills an otherwise empty slot also used
        // between English words. A small tsu in a name keeps its full cell.
        const float scale = width == 11.25f ? .75f : width == 15.f ? 1.f : 0.f;
        const bool space = code == 0x8362 && h == 19 && scale && same && run.latin &&
                           x > prev.x && x - prev.x <= 12 * scale;
        if (kana[idx] && adjacent) r[25] = kana[idx];
        run.kana = scale && !space && code >= 0x8340 && code <= 0x8396 && (!kana[idx] || adjacent);
        run.latin = (code >= 0x824f && code <= 0x8258) || (code >= 0x8260 && code <= 0x8279) ||
                    (code >= 0x8281 && code <= 0x829a);
        prev = {frame, clip, v.z, x, y, x + 16 * scale};
        return space;
    }
    struct Pen {
        Row row;
        float step;
    } pens[2]{};

    static constexpr float battleAspect = 512.f * 3 / (444 * 4);
    // English dialogue uses proportional source positions, including a
    // nearly full letter for each blank. Recover word boundaries from
    // those positions, but keep line breaks and the text reveal in game.
    void dialogue(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end, float &y,
                  float &bottom) {
        const unsigned idx = (r[25] - firstMask) / 4096;
        const float width = end - x;
        if (commandSize && idx < latin.size() && commandLabel(r, v, frame, clip, x, end, y, bottom, idx)) return;
        if (idx >= latin.size() || !latin[idx].step) return;
        const int top = (clip >> 32) & 2047;
        const int span = int((clip >> 16) & 2047) + 1 - int(clip & 2047);
        // The battle log uses compact cells on the wide message scissor.
        // Use one em for the entire line, including values inserted by the
        // game. Keep the two-pixel shake and the original reveal positions.
        const bool battle = bottom - y == 19.f && (width == 11.25f || width == 15.f) &&
                            top >= 340 && top <= 344 && (span == 372 || span == 496);
        const bool field = bottom - y == 23.f && (width == 15.75f || width == 21.0625f) &&
                           top >= 280 && span > 360;
        if (!battle && !field) return;
        const float scale = (width == 15.75f || width == 11.25f) ? .75f : 1.f;
        const auto &letter = latin[idx];
        auto &pen = pens[v.r < 64 && v.g < 64 && v.b < 64];
        auto &prev = pen.row;
        const float gap = (x - prev.x) / scale - pen.step;
        float start = x;
        const bool continues = prev.frame == frame && prev.clip == clip && prev.z == v.z &&
                               prev.y == y && x > prev.x && gap >= -2 && gap <= 23;
        if (continues) start = prev.next + (gap >= 8 ? (battle ? 5.f : 6.f) * scale : 0.f);
        // A name from the save can be in kana even in an English sentence.
        // Keep its own glyph and bearing, but continue the proportional pen.
        if (!letter.mask) {
            if (!continues) return;
            start = std::min(start, x);
            prev = {frame, clip, v.z, x, y, start + letter.step * scale};
            pen.step = letter.step;
            x = start;
            end = start + width;
            return;
        }
        // The 512 by 444 game grid is presented at 4:3 even inside the
        // wide HUD. A square battle mask needs narrower source pixels.
        const float size = battle ? 20.25f * battleAspect : 24.f;
        const float advance = letter.advance * (size / 18.f) * scale;
        // Preserve the original line budget on exceptionally wide runs.
        start = std::min(start, x + 2 * scale);
        prev = {frame, clip, v.z, x, y, start + advance};
        pen.step = letter.step;
        x = start + (advance - size * scale) * .5f;
        end = x + size * scale;
        const float pad = battle ? .625f : 2.f;
        y -= pad;
        bottom += pad;
        r[25] = letter.mask;
    }

    // Small command windows advance by a full Japanese cell even when
    // the label is Latin. Keep the grid and cursor anchors, and measure
    // each word in the same proportional face as the dialogue.
    float commandSize = 0;
    Row commandRows[2]{};
    bool commandLabel(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip,
                      float &x, float &end, float &y, float &bottom, unsigned idx) {
        const float width = end - x;
        if (bottom - y != 19.9375f || (width != 11.25f && width != 15.f)) return false;
        const float scale = width / 15.f;
        const int w = int(((clip >> 16 & 2047) + 1 - (clip & 2047)) / scale);
        const int top = int(clip >> 32 & 2047);
        if (!((w == 192 && top == 22) || (w == 208 && (top == 386 || top == 361)))) return false;
        const auto &letter = latin[idx];
        if (!letter.mask) return false;
        const bool shadow = v.r == 40 && v.g == 40 && v.b == 40;
        auto &prev = commandRows[shadow];
        const float gap = (x - prev.x) / scale;
        const bool continued = prev.frame == frame && prev.z == v.z && prev.clip == clip &&
                               prev.y == y && gap > 0 && gap <= 21;
        const float origin = (clip & 2047) + (shadow ? 1.125f : 0.f) * scale;
        const float cell = w == 192 ? 80.f : 96.f;
        const float anchor = (x - origin) / scale > cell ? cell + 32.f : 32.f;
        const float start = continued ? prev.next : origin + anchor * scale;
        const float size = 18.f * commandSize;
        const float cellWidth = w == 208 ? (size + 1.f) * battleAspect : size;
        const float advance = letter.advance * (cellWidth / 18.f) * scale;
        prev = {frame, clip, v.z, x, y, start + advance};
        x = start + (advance - cellWidth * scale) * .5f;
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
    bool partyStat(uint32_t *r, const Vertex &v, uint64_t clip, unsigned code,
                   float &x, float &end, float &y, float &bottom) const {
        if (!stats[12].mask) return false;
        const float w = end - x;
        const float scale = (w == 11.25f || w == 11.4375f) ? .75f : 1.f;
        if (scale == 1.f && w != 15.f && w != 15.3125f) return false;
        const int width = int((((clip >> 16 & 2047) + 1) - (clip & 2047)) / scale);
        const int top = (clip >> 32) & 2047;
        const int height = int(clip >> 48 & 2047) + 1 - top;
        const float shadow = v.r == 40 && v.g == 40 && v.b == 40 ? 1.5f : 0.f;
        const float dy = y - top - shadow;
        const bool card = width == 96 && height == 90 && top >= 228 && top <= 292 &&
                          (dy == 21 || dy == 42 || dy == 63);
        const bool strip = width >= 96 && width <= 336 && (width - 16) % 80 == 0 &&
                           top == 334 && (dy == 24 || dy == 46 || dy == 68);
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
        } else return false;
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
    bool compact(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip,
                 float &x, float &end, float &y, float &bottom, unsigned idx) {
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
        const bool adjacent = prev.frame == frame && prev.z == v.z && prev.clip == clip &&
                              prev.y == y && gap > 0 && gap <= 27;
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
        const float advance = digit ? 8.75f : letter.advance * .93f;
        float start = dx;
        if (stats) {
            // Reserve five columns for experience. Longer values can move
            // the separator and label as a pair without losing any digits.
            if (digit) {
                if (adjacent) start = prev.next;
                else if (dy == 200) start = 10.f;
                else start = 27.5f + (dx < 16 ? 0 : dx < 32 ? 1 : 2) * advance;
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
            if (adjacent && run.code != 'E')
                start = std::min(dx + 2.f, prev.next + (gap >= 17 ? 5.f : 0.f));
            if (adjacent && run.code == 'E' && dx >= 24 && dx <= 38)
                start = w == 192 ? 26.f : 34.f;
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
        if ((w == 272 || w == 273 || w == 288 || w == 289) && (dy == 24 || dy == 46) &&
            dx >= 76 && dx <= 210 && (cursor || (f.code >= 0x8250 && f.code <= 0x8254))) {
            auto &row = volume[shadow][dy == 46];
            if (f.code == 0x8250 && dx >= 88 && dx <= 110)
                row = {frame, clip, top};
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
        const bool strip = w >= 96 && (w - 16) % 80 == 0 && h == 98 &&
                           (dy == 24 || dy == 46 || dy == 68);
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
    void button(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end, float y, float h) {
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
            if (c == 0x8edf || c == 0x97ce) {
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
        const bool slotButton = (c == 'o' || c == 0x828f) && (previous == 's' || previous == 0x8293) &&
                                active(prompts::slots);
        switch (c) {
        case 0x817e: action = prompts::cross; break;
        case 'o': case 0x828f:
            if (!slotButton) return;
            action = prompts::circle;
            break;
        case 0x819b: action = prompts::circle; break;
        case 0x81a0: action = prompts::square; break;
        case 0x81a2: action = prompts::triangle; break;
        case 0x826b: case 'L': action = prompts::left; break;
        case 0x8271: case 'R': action = prompts::right; break;
        default: return;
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
            if (rtl) x -= extra;
            else end += extra;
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
        x = pen + (advance - width) * .5f;
        end = x + width;
    }
    bool japanese = false;
    void japaneseLine(uint64_t clip, unsigned code, float &x, float &end, float h) const {
        const int left = clip & 2047, top = (clip >> 32) & 2047;
        const int span = int(clip >> 16 & 2047) + 1 - left;
        const float width = end - x;
        if (h != 23.f || (width != 15.75f && width != 21.0625f) ||
            top < 280 || (span != 372 && span != 496)) return;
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
    void typeset(uint32_t *r, const Vertex &v, uint64_t frame, uint64_t clip, float &x, float &end, float &y,
                 float &bottom) {
        const float h = bottom - y;
        const unsigned idx = (r[25] - firstMask) / 4096;
        if (wordSpace(r, v, frame, clip, x, end - x, y, h, idx)) {
            end = x;
            return;
        }
        const bool positioned = (idx < codes.size() && partyStat(r, v, clip, codes[idx], x, end, y, bottom)) ||
                                (idx < figures.size() && idx < latin.size() &&
                                 compact(r, v, frame, clip, x, end, y, bottom, idx));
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
        if (figures.empty() && idx < latin.size() && r[25] == firstMask + idx * 4096)
            dialogue(r, v, frame, clip, x, end, y, bottom);
        if (japanese && idx < codes.size()) japaneseLine(clip, codes[idx], x, end, h);
        const unsigned resolved = (r[25] - firstMask) / 4096;
        if (y >= 290 && v.r > 48 && journey::talking)
            journey::append(x, y, end - x, bottom - y, resolved, frame);
        if (resolved < pixelCount && typography::pixel.load(std::memory_order_relaxed))
            r[25] = 0x80000000u | (firstPixel + resolved * 64);
    }
    // BFT1 contains coverage from open fonts only. Build the upload dictionary in memory
    // from the selected disc. Never serialize the lookup keys or copy them to a package.
    bool catalog(std::ifstream &in, std::vector<uint32_t> &words) {
        const auto lang = os::env("BIANCA_FONT_LANGUAGE");
        const bool zh = lang == "zh";
        const bool ar = lang == "ar";
        const bool es = lang == "es";
        const bool latinDisc = es || lang == "en";
        const bool translated = lang == "ja" && os::env("BIANCA_TRANSLATION") == "ds-en";
        japanese = lang == "ja" && !translated;
        // Japanese command labels have five cells. The English disc
        // uses up to seven. Other discs keep their own menu metrics.
        commandSize = translated ? 1.125f : lang == "en" ? .96f : 0.f;
        if (!ar && !zh && lang != "ja" && !latinDisc) return false;
        std::ifstream disc(os::path(os::env("BIANCA_FONT_DISC")), std::ios::binary);
        const size_t bytes = ar ? 851872 : zh ? 714376 : (latinDisc ? 649216 : 647584);
        std::string msf(bytes, 0);
        if (!disc.seekg(ar ? 3594756096LL : zh ? 512720896 : 1291960320).read(msf.data(), bytes)) return false;
        auto word = [&](size_t i) {
            uint32_t v;
            std::memcpy(&v, msf.data() + i, 4);
            return v;
        };
        struct Entry {
            uint32_t id, mask;
            float advance;
            uint32_t flags;
        };
        static_assert(sizeof(Entry) == 16);
        uint32_t count[2];
        if (!in.read(reinterpret_cast<char *>(count), 8) || count[0] > 32768 || count[1] > 65536) return false;
        std::vector<Entry> records(count[1]);
        if (!in.seekg(12 + 16384ULL * count[0]).read(reinterpret_cast<char *>(records.data()), 16 * count[1]) ||
            in.peek() != EOF)
            return false;
        in.clear();
        std::unordered_map<unsigned, Entry> lookup;
        for (auto e : records) {
            if (e.mask >= count[0] || !(e.advance >= 2 && e.advance <= 18) || e.flags > 3 ||
                !lookup.emplace(e.id, e).second)
                return false;
        }
        const bool joined = ar && lookup.count((11u << 16) | 0xe440);
        const bool tabular = ar && lookup.count((9u << 16) | 0x824f);
        struct Glyph {
            Entry entry;
            unsigned group, advance;
        };
        std::unordered_map<std::string, Glyph> glyph;
        std::unordered_map<unsigned,std::string> aliases;
        const int size = zh ? 20 : 24;
        size_t cursor = 0x330;
        for (unsigned group : {16u, 32u, 48u}) {
            auto n = word(group);
            if (n > 4096 || n > (bytes - cursor) / 8) return false;
            for (unsigned i = 0; i < n; i++, cursor += 8) {
                unsigned code = word(cursor) & 65535, off = word(cursor + 4);
                if (off > bytes - size * size / 2) return false;
                // The Arabic disc carries both the old Japanese archive and an
                // active replacement. Reuse unchanged Japanese cells only.
                const unsigned style = ar ? (code >= 0xe400 ? (joined ? 11 : 8) : 0)
                                          : zh ? 3 : lang == "ja" ? 0 : group == 48 ? 2 : 1;
                // Spanish uses spare kana slots for accented letters and inverted marks.
                // The compact Japanese font has a closing double quote
                // but no apostrophe. Local English labels use that slot.
                const bool apostrophe = translated && code == 0x8168;
                auto it = lookup.find((style << 16) | (apostrophe ? 0x8166 : code));
                if (es && group != 16) {
                    auto accent = lookup.find(((group == 48 ? 15u : 14u) << 16) | code);
                    if (accent != lookup.end()) it = accent;
                }
                if (tabular && (group == 48 || code == 0x1004)) {
                    auto number = lookup.find((9u << 16) | code);
                    if (number != lookup.end()) it = number;
                }
                if (it == lookup.end()) continue;
                auto raw = msf.substr(off, size * size / 2);
                // Some local aliases are intentionally blank (English menu
                // spacing shares a kana code). Never replace empty uploads.
                if (raw.find_first_not_of(char(0)) == std::string::npos) continue;
                if (journey::playing && (group == 32 || !aliases.count(code))) {
                    aliases[code] = raw;
                    if (style == 11)
                        journey::widths[code] = std::clamp(float((word(cursor) >> 16) & 255), 2.f, 24.f) / 24.f;
                }
                // The compact Arabic font reuses some Japanese cells. Prefer
                // the active cluster over that stale alias, but preserve a
                // basic Arabic positional form shared by multiple clusters.
                if (ar && code >= 0xe4c2) {
                    auto previous = glyph.find(raw);
                    if (previous != glyph.end() && (previous->second.entry.id & 65535) >= 0xe400)
                        continue;
                }
                // Some unused kanji on the Spanish disc alias the same bitmap.
                if (es && code >= 256) {
                    auto previous = glyph.find(raw);
                    if (previous != glyph.end() && (previous->second.entry.id >> 16) >= 14) continue;
                }
                glyph[raw] = {it->second, group, (word(cursor) >> 16) & 255};
            }
        }
        if (glyph.empty() || glyph.size() > 4096) return false;
        std::vector<uint32_t> masks(glyph.size() * 4096);
        std::unordered_map<std::string, unsigned> keys;
        std::vector<Metric> pen;
        for (const auto &[raw, g] : glyph) {
            const auto &e = g.entry;
            unsigned char src[16384];
            if (!in.seekg(12 + 16384ULL * e.mask).read(reinterpret_cast<char *>(src), sizeof(src))) return false;
            auto *dst = reinterpret_cast<unsigned char *>(masks.data() + 4096 * keys.size());
            if ((e.flags & 2) || (e.id >> 16) == 9 || (e.id >> 16) == 11 || (e.id >> 16) == 15)
                std::memcpy(dst, src, sizeof(src));
            else {
                // Retain side bearings, alignment and baseline of the local cell.
                const bool small = g.group == 48 && !zh;
                // Arabic menus sample the full 24 columns with 20 active rows.
                const int w = small && !ar ? 16 : size, h = small ? 20 : size;
                int x0 = w, x1 = 0, y0 = h, y1 = 0;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++) {
                        unsigned v = static_cast<unsigned char>(raw[(y * size + x) / 2]);
                        if (((v >> ((x & 1) * 4)) & 15) < 4) continue;
                        x0 = std::min(x0, x);
                        x1 = std::max(x1, x + 1);
                        y0 = std::min(y0, y);
                        y1 = std::max(y1, y + 1);
                    }
                if (x1 <= x0 || y1 <= y0) continue;
                auto edge = [](int x, int dim) {
                    return std::clamp((128 * x - 64 + (dim - 1) / 2) / (dim - 1), 2, 126);
                };
                x0 = edge(x0, w);
                x1 = edge(x1, w);
                y0 = edge(y0, h);
                y1 = edge(y1, h);
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++) {
                        const int u = ((x - x0) * 128 + 64) / (x1 - x0), v = ((y - y0) * 128 + 64) / (y1 - y0);
                        dst[128 * y + x] = src[128 * v + u];
                    }
            }
            if (joined) {
                float width = 0;
                if ((e.id >> 16) == 11 && g.advance && g.advance <= 24) {
                    // Small menu cells span 23 units. Dialogue samples 21
                    // and advances an extra unit between letters.
                    width = (16.f / e.advance) * (g.group == 48 ? g.advance / 23.f : (g.advance + 1) / 21.f);
                }
                arabicWidths.push_back(width);
            }
            if (tabular) {
                const unsigned code = e.id & 65535;
                figures.push_back({(e.id >> 16) == 9 || code == 0x1008 ? code : 0u, e.advance});
            }
            if (latinDisc || tabular || translated) {
                // The patch uses a full-size alias for the apostrophe,
                // but advances it like narrow punctuation.
                const unsigned code = e.id & 65535;
                const float step = code == 0x8392 ? 8.f : float(g.advance + 1);
                const bool accent = (e.id >> 16) == 14 || (e.id >> 16) == 15;
                auto metric = lookup.find(((accent ? 16u : 12u) << 16) | code);
                const bool letter = (code >= 0x8260 && code <= 0x8279) || (code >= 0x8281 && code <= 0x829a) ||
                                    (code >= 'A' && code <= 'Z') || (code >= 'a' && code <= 'z');
                // The English patch repurposes some kana cells for punctuation.
                // On a Japanese disc the same codes still belong to names.
                const bool nativeKana = translated && ((code >= 0x829f && code <= 0x82f1) ||
                                                       (code >= 0x8340 && code <= 0x8396));
                const bool use = tabular ? (letter || code == 0x8146) : (g.group == 32 || g.group == 48);
                if (nativeKana)
                    latin.push_back({0, step, 0});
                else if (use && metric != lookup.end())
                    latin.push_back({metric->second.mask, step, metric->second.advance});
                else
                    latin.push_back({});
            }
            if (latinDisc) {
                const unsigned code = e.id & 65535;
                const auto jp = lookup.find(code);
                const bool alias = g.group == 48 && code >= 0x8340 && code <= 0x8396 &&
                                   jp != lookup.end() && jp->second.mask != e.mask;
                kana.push_back(alias ? jp->second.mask : ~0u);
            }
            if (zh) pen.push_back({e.advance, e.flags & 1});
            codes.push_back(e.id & 65535);
            keys.emplace(raw, unsigned(words.size() + keys.size() * 4096));
        }
        if (keys.empty()) return false;
        firstMask = unsigned(words.size());
        words.insert(words.end(), masks.begin(), masks.begin() + keys.size() * 4096);
        std::unordered_map<unsigned, unsigned> offsets;
        auto resolve = [&](unsigned &mask) {
            auto [it, fresh] = offsets.emplace(mask, unsigned(words.size()));
            if (fresh) {
                words.resize(words.size() + 4096);
                if (!in.seekg(12 + 16384ULL * mask).read(reinterpret_cast<char *>(words.data() + it->second), 16384))
                    return false;
            }
            mask = it->second;
            return true;
        };
        if (lang == "ja") {
            for (unsigned i = 0; i < std::size(stats); ++i) {
                auto hit = lookup.find((9u << 16) | statCode(i));
                if (hit == lookup.end()) break;
                stats[i] = {hit->second.mask, hit->second.advance};
                if (!resolve(stats[i].mask)) return false;
            }
        }
        for (auto &letter : latin)
            if (letter.advance && !resolve(letter.mask)) return false;
        for (auto &mask : kana) {
            if (mask == ~0u) mask = 0;
            else if (!resolve(mask)) return false;
        }
        for (unsigned i = 0; i < std::size(caps); ++i) {
            auto hit = lookup.find((10u << 16) | i);
            if (hit == lookup.end()) continue;
            auto offset = words.size();
            words.resize(offset + 4096);
            if (!in.seekg(12 + 16384ULL * hit->second.mask).read(reinterpret_cast<char *>(words.data() + offset), 16384))
                return false;
            caps[i] = unsigned(offset);
        }
        pixelBank(words);
        if (journey::playing) {
            journey::glyphs.clear();
            for (const auto &[code, raw] : aliases) {
                auto it = keys.find(raw);
                if (it != keys.end())
                    journey::glyphs[code] = (it->second - firstMask) / 4096;
            }
            journey::masks.resize(pixelCount);
            for (size_t k = 0; k < pixelCount; ++k) {
                auto src = reinterpret_cast<const unsigned char *>(words.data() + firstMask + 4096 * k);
                for (int y = 0; y < 64; y++)
                    for (int x = 0; x < 64; x++) {
                        int i = y * 256 + x * 2;
                        journey::masks[k][y * 64 + x] = (src[i] + src[i + 1] + src[i + 128] + src[i + 129] + 2) / 4;
                    }
            }
        }
        ink.swap(keys);
        metrics.swap(pen);
        verbose = std::getenv("BIANCA_HD_STATS") != nullptr;
        std::fprintf(stderr, "[ui-hd] %s: %zu open-font masks, %zu proportional advances\n", lang.c_str(),
                     ink.size(), metrics.size());
        return true;
    }
    bool verbose = false;
    void install(std::vector<uint32_t> &words) {
        *this = Ui{};
        const auto path = os::env("BIANCA_HD_UI");
        if (path.empty()) return;
        std::ifstream in(os::path(path), std::ios::binary);
        if (!in) {
            std::fprintf(stderr, "[ui-hd] cannot open font bank, using original UI\n");
            return;
        }
        auto read = [&](void *dst, size_t len) { return bool(in.read(reinterpret_cast<char *>(dst), len)); };
        char magic[4];
        uint32_t count;
        if (!read(magic, 4)) return;
        if (!std::memcmp(magic, "BFT1", 4)) {
            if (!catalog(in, words)) std::fprintf(stderr, "[ui-hd] invalid font data; keeping original UI\n");
            return;
        }
        if ((std::memcmp(magic, "BHD1", 4) && std::memcmp(magic, "BHD2", 4)) || !read(&count, 4) || !count ||
            count > 4096)
            return;
        std::unordered_map<std::string, unsigned> map;
        std::vector<uint32_t> masks(count * 4096);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t n;
            if (!read(&n, 4) || (n != 200 && n != 288)) return;
            std::string k(n, 0);
            if (!read(k.data(), n) || !read(masks.data() + 4096 * i, 16384)) return;
            map.emplace(std::move(k), unsigned(words.size()) + 4096 * i);
        }
        if (map.size() != count) return;
        if (magic[3] == '2') {
            static_assert(sizeof(Metric) == 8);
            std::vector<Metric> m(count);
            if (!read(m.data(), count * sizeof(Metric))) return;
            for (const auto &a : m)
                if (!(a.advance >= 2.f && a.advance <= 18.f) || a.menu > 1) return;
            if (in.peek() != EOF) return;
            firstMask = unsigned(words.size());
            metrics.swap(m);
            std::fprintf(stderr, "[ui-hd] proportional text, %u advances\n", count);
        }
        if (in.peek() != EOF) return;
        firstMask = unsigned(words.size());
        words.insert(words.end(), masks.begin(), masks.end());
        pixelBank(words);
        ink.swap(map);
        titles(path, words);
        verbose = std::getenv("BIANCA_HD_STATS") != nullptr;
        fprintf(stderr, "[ui-hd] enabled %u outline masks and vector windows\n", count);
    }
    void begin(unsigned bp, unsigned psm, unsigned x, unsigned y, unsigned w, unsigned total) {
        if (bp != 0x3f6c || ink.empty()) return;
        used = cached = want = 0;
        if (psm == 20 && !x && !y && (w == 20 || w == 24) && total == w * w) want = total / 2;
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
