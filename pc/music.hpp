#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>

// The IOP must see every decoded block and IRQ on its own clock. Only the
// player-facing mix of the two MTXADPCM voices crosses this queue. Effects
// still follow the game. No allocation or locking on the audio thread.
namespace music {
struct Frame {
    std::int16_t l, r;
};

class Stream {
    // SPSC, about 175 seconds of stereo. If the player stays at high speed
    // for an entire track, drain the cached phrase before accepting another
    // contiguous region. Never decimate music when the producer gets ahead.
    static constexpr unsigned capacity = 1u << 23;
    std::unique_ptr<Frame[]> data;
    std::atomic<std::uint64_t> head{}, tail{}, start{}, levels{};
    bool draining = false;
    float gain[4]{};
    std::uint64_t previous = 0;

  public:
    std::atomic<bool> accelerated{}, paused{};
    bool separate = false; // producer only
    void reset() {
        separate = draining = false;
        start.store(head.load());
        levels.store(0);
    }
    void begin() {
        reset();
        if (!data)
            data.reset(new Frame[capacity]);
        separate = true;
    }
    void feed(const std::int16_t *left, const std::int16_t *right, unsigned n, const int (&level)[4]) {
        std::uint64_t packed = 0;
        for (unsigned i = 0; i < 4; ++i)
            packed |= std::uint64_t(std::uint16_t(level[i])) << (16 * i);
        levels.store(packed, std::memory_order_relaxed);
        const auto at = head.load(std::memory_order_relaxed);
        const auto used = at - tail.load(std::memory_order_acquire);
        if (used + n > capacity)
            draining = true;
        if (draining && used > 48000)
            return;
        draining = false;
        for (unsigned j = 0; j < n; ++j)
            data[(at + j) & (capacity - 1)] = {left[j], right[j]};
        head.store(at + n, std::memory_order_release);
    }
    void mix(std::int16_t *out, std::size_t n) {
        const auto first = start.load();
        auto pos = std::max(tail.load(std::memory_order_relaxed), first);
        const auto end = head.load(std::memory_order_acquire);
        if (previous != first) {
            previous = first;
            std::fill_n(gain, 4, 0.f);
            tail.store(pos, std::memory_order_release);
        }
        if (pos == end || paused.load())
            return;
        auto packed = levels.load(std::memory_order_relaxed);
        float target[4];
        for (unsigned i = 0; i < 4; ++i)
            target[i] = std::int16_t(packed >> (16 * i)) / 32768.f;
        for (std::size_t j = 0; j < n && pos < end; ++j, ++pos) {
            auto f = data[pos & (capacity - 1)];
            for (int k = 0; k < 4; ++k)
                gain[k] += (target[k] - gain[k]) * .01f;
            for (int c = 0; c < 2; ++c) {
                auto &sample = out[2 * j + c];
                sample = std::int16_t(std::clamp(int(sample) + int(f.l * gain[c] + f.r * gain[c + 2]), -32768, 32767));
            }
        }
        tail.store(pos, std::memory_order_release);
    }
};
inline Stream stream;
} // namespace music
