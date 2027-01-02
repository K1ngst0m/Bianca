#pragma once
#include "../../pc/cartridge.hpp"
#include "../../pc/ds_overlay.hpp"

namespace ps2::gs::gpu::skin {
// Keep anchors with their GS page across the duplicate field and redraws.
// Only matched rows in compact menus and complete battle cards qualify.
struct Artwork {
    struct Row {
        float y, iconLeft, end;
        unsigned z, space;
        float scale;
        std::u16string text;
    };
    struct Page {
        std::vector<Row> rows;
        std::map<unsigned, unsigned> cards;
        float scale = 1;
    } pages[2];
    unsigned faces{}, items{};
    bool korean = false;
    std::array<ds_overlay::Icon, 264> icons{};
    void install(std::vector<uint32_t> &words) {
        *this = {};
        korean = os::env("DQ5_LANGUAGE") == "ko";
        if (os::env("BIANCA_DS_DISABLED") == "1") return;
        if (const auto *lib = companions::library()) {
            faces = unsigned(words.size());
            words.resize(words.size() + lib->faces.size() / 4);
            std::memcpy(words.data() + faces, lib->faces.data(), lib->faces.size());
        }
        auto folder = companions::companionFolder();
        if (folder.empty()) return;
        std::ifstream in(folder / "items.bicons", std::ios::binary);
        char magic[8];
        if (!in.read(magic, 8) || std::memcmp(magic, "B5ICON01", 8)) return;
        const unsigned begin = unsigned(words.size());
        const unsigned pixels = unsigned(icons.size()) * 32 * 32;
        words.resize(begin + pixels);
        if (!in.read(reinterpret_cast<char *>(words.data() + begin), pixels * 4) || in.peek() != EOF)
            words.resize(begin);
        else {
            items = begin;
            for (unsigned i = 1; i < icons.size(); ++i)
                icons[i] = ds_overlay::Icon::measure(words.data() + begin + i * 1024);
        }
    }
    void clear(unsigned bp) {
        if (bp != 0 && bp != 4096) return;
        auto &page = pages[bp >> 12];
        page.cards.clear();
        page.rows.clear();
    }
    void cursor(uint64_t clip, float &x, float &end, float &y, float &bottom) const {
        const float width = end - x;
        if (items && journey::itemIcons && bottom - y == 16 && (width == 12 || width == 16))
            ds_overlay::ItemColumns::list(clip, width / 16, korean).cursor(x, end, y, bottom);
    }
    void glyph(unsigned bp, unsigned code, const Vertex &v, uint64_t clip, float &x, float &end, float &y, float &bottom) {
        const float h = bottom - y;
        if ((bp && bp != 4096) || h < 19.75f || h > 20.25f) return;
        const float w = end - x;
        const float scale = w < 13 ? .75f : 1.f;
        // The equipment E uses a different sprite size from an E in the name.
        // The Korean disc has a cell of its own for it, in either size.
        const bool mark = korean ? code == 'E'
                                 : code == 0x8264 && h == 20.125f && (w == 11.4375f || w == 15.3125f);
        if (items && journey::itemIcons && mark) {
            ds_overlay::ItemColumns::list(clip, scale, korean).equipped(x, end, y, bottom, v.r < 64);
            return;
        }
        auto &page = pages[bp >> 12];
        const unsigned left = clip & 2047, top = (clip >> 32) & 2047;
        const unsigned width = ((clip >> 16) & 2047) + 1 - left, height = ((clip >> 48) & 2047) + 1 - top;
        if (v.r >= 64 && faces && journey::battlePortraits && width == 96 * scale && height == 90 && top >= 228 && top <= 292) {
            page.cards[left] = top;
            page.scale = scale;
            return;
        }
        if (!items || !journey::itemIcons || width < 96 * scale || height < 40 || y < top || y + 16 > top + height)
            return;
        const auto columns = ds_overlay::ItemColumns::list(clip, scale, korean);
        const float anchor = x;
        columns.label(x, end, v.r < 64);
        if (v.r < 64) return;
        auto &rows = page.rows;
        if (rows.empty() || rows.back().y != y || rows.back().z != v.z || anchor <= rows.back().end ||
            anchor - rows.back().end > 23 * scale) {
            if (rows.size() >= 128 || anchor < left + 18 * scale) return;
            const bool list = columns.gutter && anchor == left + columns.gutter * scale;
            const float start = list ? columns.iconLeft() : anchor - 17 * scale;
            const unsigned space = list ? columns.iconWidth : 16;
            rows.push_back({y, start, anchor, v.z, space, scale, {}});
        }
        rows.back().end = anchor;
        if (auto key = ds_overlay::normalize(code)) rows.back().text += key;
    }
    void display(unsigned bp, std::array<uint32_t, 64> &params) const {
        if (bp && bp != 4096) return;
        const auto &p = pages[bp >> 12];
        unsigned count = 0;
        auto draw = [&](unsigned offset, int x, int y, unsigned w, unsigned h, unsigned style) {
            if (count == 14 || x < 0 || y < 0) return;
            unsigned at = 20 + 3 * count++;
            params[at] = offset;
            params[at + 1] = unsigned(x) | unsigned(y) << 16;
            params[at + 2] = w | h << 8 | style;
        };
        if (faces && journey::battlePortraits) {
            unsigned members = ds_overlay::party.load();
            // Keep the whole party in the same style even if a setting changes mid-frame.
            const bool framed = journey::portraitFrame;
            const unsigned side = framed ? 56 : 48;
            const unsigned gap = framed ? 7 : 1;
            for (auto [left, top] : p.cards) {
                unsigned id = members & 127;
                if (id && id < 96) {
                    draw(faces + id * 48 * 48, int(left + (96 - side) / 2 * p.scale), top - side - gap,
                         unsigned(side * p.scale), side, 1u << 16 | unsigned(bool(members & 128)) << 17);
                }
                members >>= 8;
            }
        }
        if (items && journey::itemIcons) {
            const unsigned height = typography::FontSize::pixels(14, 15);
            auto index = ds_overlay::labels();
            if (index) for (auto &row : p.rows) {
                auto it = index->find(row.text);
                if (it == index->end() || it->second >= icons.size()) continue;
                const auto icon = icons[it->second];
                if (!icon.width) continue;
                const unsigned space = unsigned(row.space * row.scale + .5f);
                const auto size = icon.fit(row.scale, space, height);
                const int x = int(row.iconLeft + (space - size.w) * .5f + .5f);
                const int y = int(row.y + (20 - size.h) * .5f + .5f);
                draw(items + it->second * 1024 + icon.offset, x, y, size.w, size.h,
                     icon.width << 18 | icon.height << 24);
            }
        }
        params[19] = count;
    }
};
inline Artwork artwork;
} // namespace ps2::gs::gpu::skin
