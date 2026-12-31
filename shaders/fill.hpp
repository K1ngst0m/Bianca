#pragma once
#include <bit>
#include <initializer_list>
#include <cstdint>

namespace bianca::draw {
enum class Fill { none, clear, alpha, dim };
inline constexpr unsigned shapeWords = 28;
inline constexpr unsigned setupWords = 40;

// DQ5_FIELD replaces parts of load_setup and sample with constants. Require
// every setup in the batch to agree, including the second motion page.
inline bool fieldTriangles(const std::uint32_t *p, unsigned count, const std::uint32_t *setups,
                           unsigned setupCount, bool snapshot) {
    if (!count || !setupCount) return false;
    for (unsigned i = 0; i < setupCount; ++i) {
        const auto *s = setups + i * setupWords;
        // Point-sampled, fogged CT32/Z24 draws. Only IIP and blending may
        // vary. The two test modes use GEQUAL with GT or NEVER/FB_ONLY.
        if ((s[0] & ~9u) != 0xaa46u || s[3] != 0 || s[4] || s[6] != 0x31 ||
            (s[7] != 0x44206 && s[7] != 0x44210))
            return false;
        // Decoded textures with no HD override, or PSMT8 with a CT32
        // palette and no intervening writes requiring a snapshot.
        if (s[24] >= 0x10000000u && (snapshot || s[24] != 0xffffffffu || s[14] != 0x13 || s[16]))
            return false;
    }
    for (unsigned i = 0; i < count; ++i)
        if (p[i * shapeWords + 1] & ~512u) return false;
    return true;
}

// Indexed sprites with LESS alpha, GREATER depth, CT32 palette and
// no material substitution. Accept either motion page.
inline bool effectSprites(const std::uint32_t *p, unsigned count, const std::uint32_t *s, unsigned setups) {
    if (!count || !setups) return false;
    for (unsigned i = 0; i < setups; ++i, s += setupWords) {
        if (s[0] != 0xea5a || s[3] || s[4] || s[6] != 0x31 || s[16] || s[24] != 0xffffffffu ||
            (s[7] != 0x42302 && s[7] != 0x48302) || (s[14] != 0x13 && s[14] != 0x14))
            return false;
    }
    for (unsigned i = 0; i < count; ++i)
        if ((p[i * shapeWords + 1] & ~512u) != 1u) return false;
    return true;
}

// Recognize a whole-page, constant sprite. A second rectangle is permitted
// only for the separate motion surface with the very same coverage.
// The two modes below use CT32 and Z24, with no texture, masks or fog.
inline Fill match(const std::uint32_t *p, const std::uint32_t *s, unsigned count) {
    if (!count || count > 2 || p[0] || p[1] != 1 || p[2] || s[3] != 0 || s[4] || s[6] != 0x31 || !s[2] ||
        s[2] > 32 || (s[7] >> 28) || (s[1] | s[5]) % 32)
        return Fill::none;
    const unsigned width = (p[3] & 65535) + 1, height = (p[3] >> 16) + 1;
    if (width != s[2] * 64 || height > 2048 || height % 32 || width * height < 65536 ||
        s[10] != (width - 1) << 16 || s[11] != (height - 1) << 16 || p[4] || p[5] ||
        std::bit_cast<float>(p[6]) != float(width) || std::bit_cast<float>(p[7]) != float(height))
        return Fill::none;
    const unsigned blocks = width * height / 64;
    if (s[1] >= 16384 || s[5] >= 16384 || s[1] + blocks > 16384 || s[5] + blocks > 16384 ||
        (s[1] + blocks > s[5] && s[5] + blocks > s[1]))
        return Fill::none;
    if (count == 2) {
        const auto *q = p + shapeWords;
        if (q[0] || q[1] != 513 || q[2] != 2048 || q[3] != p[3] + 2048)
            return Fill::none;
        for (unsigned i : {4u, 5u, 6u, 7u, 13u, 24u})
            if (q[i] != p[i])
                return Fill::none;
    }
    // Full-page darken. Z >, alpha < AREF, KEEP on failure, no texture,
    // (zero - source) * source alpha + destination, clamped RGB.
    if (s[0] == 0xea48u && s[7] == 0x42302u)
        return Fill::dim;
    // Z always, replace both surfaces.
    if ((s[0] & 0x13ee) == 0x200 && (s[7] & 0x300) == 0x100)
        return Fill::clear;
    // Z >=, NEVER/FB_ONLY with (src - dst)*0 + dst. Only alpha changes.
    if ((s[0] & 0x16ee) == 0x268 && (s[7] & 0xff337) == 0x64210 && !s[9])
        return Fill::alpha;
    return Fill::none;
}
} // namespace bianca::draw
