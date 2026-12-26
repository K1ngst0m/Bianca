#pragma once
#include <algorithm>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace bianca::detail {
// Set on the emulation thread by a synchronous FIFO read.
inline bool missing_pixels = false;

// A process chooses once, before any GS or vector work. The fast host
// rejects every guest pixel download, even if an upload might suffice.
inline bool logic_only() {
    static const bool selected = [] {
        const char *p = std::getenv("BIANCA_NO_RASTER");
        return p && !std::strcmp(p, "1");
    }();
    return selected;
}

// Scatter a row at a time into the same address tables as the scalar GS.
// Only uncompressed, page-aligned uploads are admitted to this path.
template <unsigned Bytes, unsigned H, unsigned W>
void upload(uint8_t *memory, const uint32_t (&offsets)[H][W], unsigned base, unsigned stride, unsigned dx,
            unsigned dy, unsigned width, unsigned height, unsigned &x, unsigned &y, bool &active,
            const uint8_t *source, std::size_t count) {
    static_assert(Bytes * W * H == 8192);
    const unsigned perRow = std::max(1u, stride * 64 / W);
    while (count >= Bytes && active && width && x < width) {
        auto sx = (dx + x) & 2047u, sy = (dy + y) & 2047u;
        auto page = (base * 256 + (sx / W + (sy / H) * perRow) * 8192) & 0x3fffffu;
        auto &row = offsets[sy % H];
        auto n = std::min<unsigned>(count / Bytes, std::min(width - x, W - sx % W));
        for (unsigned i = 0; i < n; i++)
            std::memcpy(memory + page + row[sx % W + i], source + i * Bytes, Bytes);
        count -= n * Bytes;
        source += n * Bytes;
        x += n;
        if (x == width) {
            x = 0;
            if (++y >= height)
                active = false;
        }
    }
}
} // namespace bianca::detail
