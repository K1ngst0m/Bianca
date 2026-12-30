#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <string_view>

// Bitmap records are optional. Missing glyphs keep their HD mask and metrics.
namespace typography {
// Values 0 and 1 are persisted in existing profiles.
enum Style { hd, ds, count };
inline std::atomic<Style> style{hd};

// The percentage is relative to each face's tuned size. Persist the index
// independently of the letter style, screen mode and name-box preference.
struct FontSize {
    static constexpr int normal = 1;
    static constexpr int percent[]{85, 100, 110, 120};
    static constexpr const char *options[]{"85", "100", "110", "120"};
    static constexpr const char *multipliers[]{"0.85x", "1x", "1.1x", "1.2x"};
    static constexpr int count = std::size(percent);
    static inline std::atomic<int> index{normal};
    static constexpr int selected(std::string_view value, int saved) {
        for (int i = 0; i < count; ++i)
            if (value == options[i]) return i;
        return saved >= 0 && saved < count ? saved : normal;
    }
    static constexpr int next(int from, int step) {
        return (from + (step < 0 ? count - 1 : 1)) % count;
    }
    static float factor() { return percent[index] / 100.f; }
    static int pixels(int base, int limit) {
        return std::max(1, std::min(limit, (base * percent[index] + 50) / 100));
    }
};
constexpr const char *labels[] = {"HD", "DS Font"};
constexpr const char *options[] = {"hd", "ds"};
constexpr Style selected(std::string_view option, int saved) {
    if (option.empty() && saved >= 0 && saved < count) return Style(saved);
    for (int i = 0; i < count; ++i)
        if (option == options[i]) return Style(i);
    return hd;
}
constexpr Style cycle(Style from, int step) {
    return Style((from + (step < 0 ? count - 1 : 1)) % count);
}
// Optional BFT1 rows are indexed by base mask or by Party Chat code point.
constexpr uint32_t alternate = 0x80000000u, companion = 0x40000000u;
using Mask = std::array<unsigned char, 128 * 128>;
// A common sampler for host labels, names, history and companion dialogue.
// Round the pen only at the point of painting. A joined tile can be narrower
// than its em without changing the baseline or the shadow offset.
template <int Side, class Ink>
void paint(Ink &ink, const unsigned char *src, int left, int top, int w, int h, int tone, bool bitmap = false) {
    if (w <= 0 || h <= 0) return;
    const int shadow = std::max(1, h / 15);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            int alpha;
            if (bitmap) {
                alpha = src[((2 * j + 1) * Side / (2 * h)) * Side + (2 * i + 1) * Side / (2 * w)];
            } else {
                constexpr int samples = Side == 128 ? 4 : 2;
                int sum = 0;
                for (int v = 0; v < samples; ++v)
                    for (int u = 0; u < samples; ++u) {
                        int x = (i * Side + (2 * u + 1) * Side / (2 * samples)) / w;
                        int y = (j * Side + (2 * v + 1) * Side / (2 * samples)) / h;
                        sum += src[y * Side + x];
                    }
                alpha = (sum + samples * samples / 2) / (samples * samples);
            }
            if (alpha) ink.letter(left + i, top + j, tone, alpha, shadow);
        }
}
} // namespace typography
