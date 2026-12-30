#pragma once
#include <algorithm>
#include <cmath>

// Distances in original window units, measured from the outside of a tile.
// stage_runtime.py also emits these constants into the game shader.
namespace rim {
inline constexpr float radius = 6.4f;
inline constexpr float crown = 2.7f;
inline constexpr float silver = 0.67f;
inline constexpr float key = 0.115f;
inline constexpr float outer = 3.9f;
inline constexpr float inner = 3.9f;
inline constexpr float depth = 6.9f;
inline constexpr float joint = 1.25f;
// The measured profile is premultiplied. The crown transmits about a
// tenth of the light from the scene and the edges transmit more.
inline constexpr float transmission = 0.10f;
inline constexpr float edge_light = 0.12f;

// Dialogue uses a 480 by 124 panel, including 16-unit corner tiles.
inline constexpr float name_rise = 29.0f;
inline constexpr float body_drop = 8.0f;
inline constexpr float name_offset = 19.5f;
inline constexpr float name_radius = 11.5f;
inline constexpr float name_pad = 12.0f;
inline constexpr float name_inset = name_offset / 480.f;
inline constexpr float name_margin = name_pad + crown;
inline constexpr float name_height = name_rise / 124.f;
inline float opacity(float d) {
    const float t = std::clamp(std::abs(d - crown) / (d < crown ? outer : inner), 0.f, 1.f);
    return 1.f - transmission - edge_light * t;
}

inline float shade(float d) {
    const float t = std::clamp(std::abs(d - crown) / (d < crown ? outer : inner), 0.f, 1.f);
    return silver + (key - silver) * t * t * (3.f - 2.f * t);
}
inline float distance(float x, float y, float width, float height, float r) {
    const float dx = r - std::min(x, width - x);
    const float dy = r - std::min(y, height - y);
    return r - (dx > 0 && dy > 0 ? std::sqrt(dx * dx + dy * dy) : std::max(dx, dy));
}
inline float merge(float a, float b, float r) {
    const float overlap = std::max(0.f, r - std::abs(a - b));
    return std::max(a, b) + .25f * overlap * overlap / r;
}
} // namespace rim
