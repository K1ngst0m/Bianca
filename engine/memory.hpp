#pragma once
#include "session.hpp"
#include <bit>
#include <cmath>
#include <algorithm>
#include <cstring>
namespace bianca::detail {
using Bytes = std::span<const unsigned char>;
struct Memory {
    Bytes bytes;
    unsigned worldLayer() const { return word(0x818b70); }
    bool fieldWagon() const {
        bool parked = bytes[0x854a60] != 0;
        bool restricted = parked && !word(0x7042e8) && bytes[0x79add8];
        return bytes[0x799dfc] && !restricted &&
               (!parked || word(0x7b7810) || (bytes[0x84ca80 + 3328 + 6] & 1));
    }
    template <class T> T read(unsigned offset) const {
        static_assert(std::endian::native == std::endian::little);
        T result;
        std::memcpy(&result, bytes.data() + offset, sizeof result);
        return result;
    }
    uint16_t half(unsigned p) const { return read<uint16_t>(p); }
    uint32_t word(unsigned p) const { return read<uint32_t>(p); }
    std::string_view string(unsigned p, size_t capacity, bool requireEnd = false) const {
        const auto *start = reinterpret_cast<const char *>(bytes.data() + p);
        auto *end = static_cast<const char *>(std::memchr(start, 0, capacity));
        if (!end && requireEnd)
            return {};
        return {start, end ? size_t(end - start) : capacity};
    }
    Pose pose(unsigned p) const {
        const auto v = read<std::array<float, 8>>(p);
        if (v[3] != 1 || !std::all_of(v.begin(), v.end(), [](float x) { return std::isfinite(x); }))
            return {};
        return {{v[0], v[1], v[2]}, {-v[4], -v[6]}, true};
    }
};

} // namespace bianca::detail
