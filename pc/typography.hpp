#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

// Layout always uses the same fractional advances. Change only the coverage
// selected at draw time, including for dialogue recorded before a switch.
namespace typography {
inline std::atomic<bool> pixel{false};
constexpr int grid = 16;
using Tile = std::array<unsigned char, grid * grid>;

// Rasterize the open outlines on a fixed grid before display scaling. Keep
// two intermediate ink levels for thin strokes, dots and joined terminals.
// The input can also be a 56px companion or 64px history glyph.
template<int Side>
inline Tile raster(const unsigned char *src) {
    static_assert(Side >= grid);
    Tile tile;
    int strongest = 0;
    unsigned peak = 0;
    for (int j = 0; j < grid; ++j) {
        int y0 = (j * Side + grid / 2) / grid, y1 = ((j + 1) * Side + grid / 2) / grid;
        for (int i = 0; i < grid; ++i) {
            int x0 = (i * Side + grid / 2) / grid, x1 = ((i + 1) * Side + grid / 2) / grid;
            unsigned sum = 0;
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x)
                    sum += src[y * Side + x];
            unsigned area = (x1 - x0) * (y1 - y0);
            unsigned ink = (sum + area / 2) / area;
            const int pos = j * grid + i;
            tile[pos] = ink < 38 ? 0 : ink < 84 ? 96 : ink < 139 ? 184 : 255;
            if (ink > peak) {
                peak = ink;
                strongest = pos;
            }
        }
    }
    if (peak && peak < 84) tile[strongest] = 184;
    return tile;
}

// A common sampler for host labels, names, history and companion dialogue.
// Round the pen only at the point of painting. A joined tile can be narrower
// than its em without changing the baseline or the shadow offset.
template<int Side, class Ink>
void paint(Ink &ink, const unsigned char *src, int left, int top, int w, int h, int tone, const Tile *cached = nullptr) {
    const bool ds = pixel.load(std::memory_order_relaxed);
    Tile local;
    if (ds && !cached) {
        local = raster<Side>(src);
        cached = &local;
    }
    const int shadow = std::max(1, h / 15);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            int alpha;
            if (ds) {
                alpha = (*cached)[((2 * j + 1) * grid / (2 * h)) * grid + (2 * i + 1) * grid / (2 * w)];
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
