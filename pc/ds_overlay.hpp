#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string_view>
#include <string>
#include <unordered_map>

namespace ds_overlay {
// Publish immutable copies. A queued renderer must never inspect live RAM.
using Names = std::unordered_map<std::u16string, unsigned>;
inline std::mutex namesMutex;
inline std::shared_ptr<const Names> names;
inline std::shared_ptr<const Names> labels() {
    std::lock_guard guard(namesMutex);
    return names;
}
inline std::atomic<std::uint32_t> party{};

// The imported 32x32 cells have different transparent margins. Keep the
// original atlas and address just the visible rectangle of each item.
struct Icon {
    unsigned offset{}, width{}, height{};
    float factor{};
    static Icon measure(const std::uint32_t *cell) {
        unsigned left = 32, top = 32, right = 0, bottom = 0, ink = 0;
        for (unsigned i = 0; i < 32 * 32; ++i) {
            if (!(cell[i] >> 24)) continue;
            ++ink;
            left = std::min(left, i % 32);
            top = std::min(top, i / 32);
            right = std::max(right, i % 32 + 1);
            bottom = std::max(bottom, i / 32 + 1);
        }
        if (!ink) return {};
        // A typical garment fills about 5/8 of its bounding square. Match
        // its ink area, but cap the longest edge for thin or elongated items.
        const unsigned w = right - left, h = bottom - top;
        const float factor = std::min(std::sqrt(.625f / ink), 1.2f / std::max(w, h));
        return {top * 32 + left, w, h, factor};
    }

    struct Size { unsigned w, h; };
    Size fit(float scale, unsigned maxWidth, unsigned lineHeight) const {
        if (!factor || !maxWidth || !lineHeight) return {};
        // Normalize in display space before correcting for the 512x444
        // canvas. One shared scale keeps the original shape in either layout.
        const float w = (512.f * 3 / (444 * 4)) * scale * width;
        const float zoom = std::min(lineHeight * factor, maxWidth / w);
        return {std::max(1u, unsigned(w * zoom + .5f)), std::max(1u, unsigned(height * zoom + .5f))};
    }
};

// The inventory and sell lists have 36 and 28 units before the name. The
// Korean disc writes a narrower blank there, so its names start 6 units
// further to the left.
// Keep price and right-edge anchors. The triangle's visible ink occupies
// the middle of its 16-unit sprite (see window.wgsl).
struct ItemColumns {
    float left, scale;
    unsigned gutter;
    static ItemColumns list(std::uint64_t clip, float scale, bool korean = false) {
        const unsigned left = clip & 2047, top = (clip >> 32) & 2047;
        const unsigned width = ((clip >> 16) & 2047) + 1 - left;
        const unsigned height = ((clip >> 48) & 2047) + 1 - top;
        const unsigned gutter = width == 192 * scale ? 36 : width == 288 * scale ? 28 : 0;
        return {float(left), scale, height == 274 && gutter ? gutter - 6 * korean : 0};
    }
    bool compact() const { return gutter <= 28; }
    float iconLeft() const { return left + (compact() ? 16.f : 21.f) * scale; }
    static constexpr unsigned iconWidth = 19;
    // Make room for the icon by taking a few units out of the advances
    // across the name. Keep glyph widths, shadows and price columns intact.
    void label(float &x, float &end, bool shadow) const {
        if (!gutter) return;
        const float local = (x - left) / scale - (shadow ? 1.5f : 0.f);
        if (local < gutter || local >= 180) return;
        const float extra = iconLeft() + (iconWidth + 2) * scale - (left + gutter * scale);
        const float shift = extra * (180 - local) / (180 - gutter);
        x += shift;
        end += shift;
    }
    void cursor(float &x, float &end, float &y, float &bottom) const {
        if (!gutter || x != left + 16 * scale) return;
        x = left + 4.5f * scale;
        end = x + (compact() ? 6.f : 9.5f) * scale;
        const float pad = compact() ? 2.5f : 1.5f;
        y += pad;
        bottom -= pad;
    }
    void equipped(float &x, float &end, float &y, float &bottom, bool shadow) const {
        if (!gutter || x != left + (shadow ? 9.5f : 8.f) * scale) return;
        // Fit the whole glyph in the marker column, keeping the original
        // aspect, row centre and the offset between the ink and its shadow.
        const float fit = compact() ? 2.f / 3 : 5.f / 6;
        const float width = (end - x) * fit;
        const float pad = (bottom - y) * (1 - fit) * .5f;
        x += (compact() ? 2.f : 5.5f) * scale;
        end = x + width;
        y += pad;
        bottom -= pad;
    }
};
inline char16_t normalize(unsigned c) {
    if (c >= 0x8260 && c <= 0x8279) c -= 0x8260 - 'A';
    if (c >= 0x8281 && c <= 0x829a) c -= 0x8281 - 'a';
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    switch (c) {
    case 0x8140: case 0xaf: case ' ': return 0;
    case 0x8392: case 0x8168: case 0xa6: return '\'';
    case 0x8383: return '-';
    case 0x8385: return '.';
    default: return char16_t(c);
    }
}
// The renderer never sees a blank cell. Most discs use the common ones
// above, the Korean disc has its own, which is a kana elsewhere.
inline std::u16string key(std::string_view bytes, unsigned blank = 0) {
    std::u16string result;
    for (size_t i = 0; i < bytes.size(); ++i) {
        unsigned c = uint8_t(bytes[i]);
        if ((c >= 0x81 && c <= 0x9f) || (c >= 0xe0 && c <= 0xfc)) {
            if (++i >= bytes.size()) return {};
            c = c * 256 + uint8_t(bytes[i]);
        }
        if (blank && c == blank) continue;
        if (auto id = normalize(c)) result += id;
    }
    return result;
}
} // namespace ds_overlay
