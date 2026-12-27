#pragma once

#include "ps2/disc.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace music {
// The title movie uses a short auto-DMA ring. During busy MPEG frames the
// producer can miss a refill and the chip then plays the previous 128 ms
// again. Follow the same PCM on the mounted disc for the dry mix only.
// Keep DMA, IRQs, guest memory, volume changes and movie controls untouched.
class MovieAudio {
    static constexpr unsigned sector = ps2::disc::kSector;
    static constexpr unsigned block = 1024; // 256 left samples then 256 right
    static constexpr unsigned half = 12 * block;
    std::array<std::uint8_t, 32 * sector> page{};
    std::array<std::uint8_t, 2 * half> pcm{};
    unsigned lba{}, bytes{}, index{}, size{}, packet{}, remaining{};
    unsigned pos{}, skip{}, base{}, next{};
    bool active{};

    bool read(std::uint8_t *out, unsigned count) {
        while (count) {
            if (index == size) {
                size = std::min<unsigned>(bytes, page.size());
                const auto sectors = (size + sector - 1) / sector;
                if (!size || !ps2::disc::read(lba, sectors, page.data()))
                    return false;
                bytes -= size;
                lba += sectors;
                index = 0;
            }
            const auto n = std::min(size - index, count);
            std::memcpy(out, page.data() + index, n);
            index += n;
            out += n;
            count -= n;
        }
        return true;
    }

    // Private stream 1, stereo PCM. Packet boundaries can split a channel.
    bool payload(std::uint8_t *out, unsigned count) {
        while (count) {
            if (!packet) {
                std::uint32_t code = 0;
                for (unsigned n = 0; code != 0x000001bdu; ++n) {
                    if (n == page.size()) return false;
                    if (index == size) {
                        std::uint8_t first;
                        if (!read(&first, 1)) return false;
                        code = (code << 8) | first;
                    } else {
                        code = (code << 8) | page[index++];
                    }
                }
                std::uint8_t h[19];
                if (!read(h, sizeof h) || h[2] != 0x83 || h[3] != 0x80 || h[4] != 10 ||
                    h[15] != 0xff || h[16] != 0xa0 || h[17] || h[18])
                    return false;
                const unsigned length = h[0] * 256u + h[1];
                if (length <= 17 || length > 4090) return false;
                packet = length - 17;
            }
            const auto n = std::min(count, packet);
            if (!read(out, n)) return false;
            packet -= n;
            count -= n;
            out += n;
        }
        return true;
    }

  public:
    bool playing() const { return active; }
    void reset() { active = false; }

    void dma(unsigned address, unsigned length, unsigned queued, const std::uint8_t *ring, unsigned available) {
        if (length != half) return reset();
        if (active) {
            if (address != next) return reset();
            next = next == base ? base + half : base;
            return;
        }
        if (queued || available < pcm.size()) return;
        const auto entry = ps2::disc::find("TITLE1.PSS");
        if (!entry || entry->directory) return;
        lba = entry->sector;
        bytes = entry->size;
        size = index = packet = 0;
        std::array<std::uint32_t, 10> h;
        if (!payload(reinterpret_cast<std::uint8_t *>(h.data()), sizeof h) ||
            std::memcmp(&h[0], "SShd", 4) || h[1] != 24 || h[2] != 1 || h[3] != 48000 ||
            h[4] != 2 || h[5] != block / 2 || std::memcmp(&h[8], "SSbd", 4) ||
            h[9] < pcm.size() || h[9] > entry->size || h[9] % block)
            return;
        // Bind only after matching two entire DMA halves, including non-silence.
        if (!payload(pcm.data(), pcm.size()) || std::memcmp(ring, pcm.data(), pcm.size()) ||
            std::all_of(pcm.begin(), pcm.end(), [](auto v) { return v == 0; }))
            return;
        remaining = h[9] - pcm.size();
        base = address;
        next = address + half;
        pos = skip = 0;
        active = true;
    }

    void align(unsigned silence) { skip = silence; }

    void sample(std::int16_t &left, std::int16_t &right) {
        if (!active) return;
        if (skip) {
            --skip;
            return;
        }
        if (pos == pcm.size()) {
            if (!remaining) {
                left = right = 0;
                return;
            }
            const unsigned n = std::min<unsigned>(remaining, pcm.size());
            pos = pcm.size() - n;
            if (!payload(pcm.data() + pos, n)) return reset();
            remaining -= n;
        }
        const auto *p = pcm.data() + (pos / block) * block + (pos % block) / 2;
        std::memcpy(&left, p, 2);
        std::memcpy(&right, p + block / 2, 2);
        pos += 4;
    }
};
inline MovieAudio movie;
} // namespace music
