#pragma once
#include "growth.hpp"
#include "memory.hpp"
namespace bianca::detail {
// Growth files use byte or word references. Both measure distance
// backward from the current output and allow overlapping copies.
inline bool unpackGrowth(std::span<const uint8_t> src, Growth &out) {
    std::array<uint8_t, Growth::bytes> data{};
    if (src.size() < 8 || std::memcmp(src.data(), "LZ", 2) || src[3] != '1' ||
        src[4] != (data.size() & 255) || src[5] != data.size() / 256 || src[6] || src[7])
        return false;
    unsigned stride = src[2] == 'W' ? 2 : src[2] == 'B' ? 1 : 0;
    if (!stride)
        return false;
    size_t p = 8, i = 0;
    auto token = [&]() {
        auto n = unsigned(src[p++]);
        if (stride == 2)
            n |= unsigned(src[p++]) << 8;
        return n;
    };
    unsigned flags = 1;
    while (i < data.size()) {
        if (p + stride > src.size())
            return false;
        if (flags == 1) {
            flags = token() | (1u << (stride * 8));
            if (p + stride > src.size())
                return false;
        }
        auto a = token();
        if (flags & 1) {
            data[i++] = uint8_t(a);
            if (stride == 2)
                data[i++] = uint8_t(a >> 8);
        } else {
            if (stride == 1 && p == src.size())
                return false;
            auto distance = stride == 2 ? (a >> 4) * 2 : ((a & 240) << 4) | src[p++];
            auto length = ((a & 15) + (stride == 2 ? 2 : 3)) * stride;
            if (!distance || distance > i || length > data.size() - i)
                return false;
            while (length--) {
                data[i] = data[i - distance];
                ++i;
            }
        }
        flags >>= 1;
    }
    return out.load(data);
}
inline bool readGrowth(Memory m, unsigned character, Growth &out) {
    if (character >= 87)
        return false;
    unsigned code = character == 10 ? 2 : character == 86 ? 0 : character;
    unsigned table = m.word(0x704b3c), index = m.half(0x6e06c0 + code * 2);
    if (index == 65535) {
        out = {};
        out.character = character;
        return true;
    }
    if (table < 0x480000 || table > m.bytes.size() - 640 || m.word(table) != 78 || index >= 78 ||
        m.word(table + 8))
        return false;
    unsigned slot = table + 16 + index * 8;
    unsigned offset = m.word(slot) & ~3u, length = m.word(slot + 4);
    if (offset < 640 || offset > m.bytes.size() - table || length > m.bytes.size() - table - offset)
        return false;
    if (!unpackGrowth(m.bytes.subspan(table + offset, length), out))
        return false;
    out.character = character;
    return true;
}
} // namespace bianca::detail
