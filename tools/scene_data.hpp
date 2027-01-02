#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace bianca::local {
using Block = std::span<const uint8_t>;
inline uint32_t number(Block bytes, size_t at) {
    if (at > bytes.size() || bytes.size() - at < 4)
        throw std::runtime_error("Truncated scene");
    return unsigned(bytes[at]) | unsigned(bytes[at + 1]) << 8 | unsigned(bytes[at + 2]) << 16 |
           unsigned(bytes[at + 3]) << 24;
}
inline bool begins(Block b, std::string_view key) {
    return b.size() >= key.size() && std::equal(key.begin(), key.end(), b.begin());
}
// A3 members use a zeroed 4 KiB history, initially at ring offset 4078.
// Copy one byte at a time. Back references can overlap their destination.
inline std::vector<uint8_t> inflate(Block data) {
    // Some translated headers overstate the compressed length. Bound
    // every read by the actual member, even if more bytes were advertised.
    if (!begins(data, "A3DATA") || data.size() < 24 || number(data, 20) < data.size() - 24)
        throw std::runtime_error("Invalid scene header");
    auto n = number(data, 16);
    if (!n || n > 32 * 1024 * 1024)
        throw std::runtime_error("Invalid scene length");
    std::vector<uint8_t> out;
    out.reserve(n);
    size_t p = 24;
    auto byte = [&]() -> unsigned {
        if (p >= data.size())
            throw std::runtime_error("Truncated scene stream");
        return data[p++];
    };
    while (out.size() < n) {
        unsigned flags = byte();
        for (unsigned i = 0; i < 8 && out.size() < n; ++i, flags >>= 1) {
            unsigned a = byte();
            if (flags & 1) {
                out.push_back(uint8_t(a));
                continue;
            }
            unsigned b = byte(), offset = a | ((b & 240) << 4);
            unsigned distance = 1 + ((unsigned(out.size()) - 19 - offset) & 4095);
            for (unsigned j = 0; j < (b & 15) + 3 && out.size() < n; ++j) {
                uint8_t v = out.size() >= distance ? out[out.size() - distance] : 0;
                out.push_back(v);
            }
        }
    }
    return out;
}
inline Block member(Block data, std::string_view tag, bool externalTail = false) {
    unsigned count = number(data, 0);
    if (data.size() < 16 || count > (data.size() - 16) / 8)
        throw std::runtime_error("Invalid scene directory");
    Block result;
    for (size_t i = 0; i < count; ++i) {
        unsigned start = number(data, 16 + 8 * i), len = number(data, 20 + 8 * i);
        if (!len)
            continue;
        // The Italian soout scene places its last message bank outside
        // the local chain. No bytes from that bank belong to this view.
        if (externalTail && i + 1 == count && start == data.size()) continue;
        if (start < 16 + count * 8 || start > data.size() || tag.size() > data.size() - start)
            throw std::runtime_error("Invalid scene member offset");
        // Some editions retained the previous size of a translated
        // message directory. Never slice or trust an unrelated member.
        if (!begins(data.subspan(start), tag))
            continue;
        if (len < tag.size() || len > data.size() - start)
            throw std::runtime_error("Invalid scene member length");
        if (!result.empty())
            throw std::runtime_error("Ambiguous scene member");
        result = data.subspan(start, len);
    }
    return result;
}
// Some English directories refer to text in alignment space or in the
// trailer after the final member. Never read through another member.
template <class Emit> void messages(Block data, bool translatedTail, Emit emit) {
    size_t countMembers = number(data, 0);
    if (data.size() < 16 || countMembers > (data.size() - 16) / 8)
        throw std::runtime_error("Invalid scene directory");
    size_t base = 0, limit = 0, tail = 0;
    for (size_t i = 0; i < countMembers; ++i) {
        size_t at = number(data, 16 + 8 * i), n = number(data, 20 + 8 * i);
        if (!n)
            continue;
        if (at < 16 + countMembers * 8 || at > data.size())
            throw std::runtime_error("Invalid scene address");
        bool text = begins(data.subspan(at), "MSDA");
        if (text && translatedTail)
            n = std::min(n, data.size() - at);
        if (n > data.size() - at)
            throw std::runtime_error("Invalid member bounds");
        if (text) {
            if (base || n < 16)
                throw std::runtime_error("Invalid message member");
            base = at;
            limit = at + n;
        }
        tail = std::max(tail, at + n);
    }
    if (!base)
        return;
    size_t next = data.size();
    for (size_t i = 0; i < countMembers; ++i) {
        size_t at = number(data, 16 + 8 * i), n = number(data, 20 + 8 * i);
        if (!n)
            continue;
        if (at > base)
            next = std::min(next, at);
        else if (at < base && at + n > base)
            throw std::runtime_error("Overlapping messages");
    }
    if (limit > next)
        throw std::runtime_error("Invalid message bounds");
    auto dir = data.subspan(base, limit - base);
    if (number(dir, 4) != 0x10000 || number(dir, 12) != 0)
        throw std::runtime_error("Invalid message directory");
    size_t count = number(dir, 8);
    if (!count || count > 16384 || count > (dir.size() - 16) / 12)
        throw std::runtime_error("Invalid message count");
    if (translatedTail)
        limit = next;
    else
        tail = data.size();
    size_t total = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t row = 16 + i * 12, pos = number(dir, row + 8);
        unsigned id = number(dir, row), pages = dir[row + 4];
        if (!pages || pos < 16 + count * 12 || pos >= data.size() - base || (total += pages) > 65536)
            throw std::runtime_error("Invalid page offset or count");
        pos += base;
        size_t bound = pos >= tail ? data.size() : limit;
        for (unsigned n = 0; n < pages; ++n) {
            if (pos >= bound)
                throw std::runtime_error("Message outside allowed text region");
            std::string_view s(reinterpret_cast<const char *>(data.data() + pos),
                               std::min<size_t>(4096, bound - pos));
            auto end = s.find(char(0));
            if (!end || end == s.npos)
                throw std::runtime_error("Invalid page length");
            emit(id, n, s.substr(0, end));
            pos += end + 1;
        }
    }
}
} // namespace bianca::local
