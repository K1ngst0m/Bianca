#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace bianca::detail {
// Match the field CPU. The smaller addend
// retains one guard bit before addition, then the result truncates.
inline float fieldRound(double value) {
    float v = float(value);
    return std::abs(v) > std::abs(value) ? std::nextafter(v, 0.f) : v;
}
inline float fieldAdd(float x, float y) {
    if (std::abs(y) > std::abs(x))
        std::swap(x, y);
    auto exponent = [](float v) { return int(std::bit_cast<uint32_t>(std::abs(v)) >> 23); };
    int gap = exponent(x) - exponent(y);
    if (gap > 24 || !exponent(y))
        return x;
    if (gap > 1)
        y = std::bit_cast<float>(std::bit_cast<uint32_t>(y) & (~0u << (gap - 1)));
    return fieldRound(double(x) + y);
}
} // namespace bianca::detail
