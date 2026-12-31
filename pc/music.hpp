#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>

// The IOP must see every decoded block and IRQ on its own clock. Only the
// player-facing mix of the two MTXADPCM voices crosses this queue.
// No allocation or locking on the audio thread.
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

// Schedule each voice at its game-time onset but keep its samples at
// 48 kHz. A new key-on can overlap the previous note, just as notes on
// different channels can. Never move the SPU read cursor or its IRQs.
namespace music {
inline std::atomic<unsigned> speed{1};

// A requested boost is an upper limit. When drawing a busy scene takes
// longer, emit more of each voice at 48 kHz to keep the listener supplied.
// This only changes how much of the mix is drained per guest tick.
inline unsigned effectRate(unsigned requested, double queuedMs, double targetMs = 80., double bandMs = 40.) {
    if (requested <= 1 || queuedMs >= targetMs) return requested;
    if (queuedMs <= targetMs - bandMs) return 1;
    return std::clamp(unsigned(requested * (queuedMs - (targetMs - bandMs)) / bandMs + .5), 1u, requested);
}
class Effects {
    static constexpr unsigned size = 1u << 16;
    struct Stereo {
        int left = 0, right = 0;
    };
    std::unique_ptr<Stereo[]> mix;
    unsigned head = 0, fraction = 0, last = 1;
    unsigned pending[48]{};

  public:
    void reset() {
        if (mix)
            std::fill_n(mix.get(), size, Stereo{});
        std::fill_n(pending, 48, 0u);
        head = fraction = 0;
    }
    void begin(unsigned rate) {
        if (!mix)
            mix.reset(new Stereo[size]);
        if (rate != last)
            fraction = 0;
        last = rate;
    }
    void voice(unsigned id, bool onset, const int (&before)[32][2], const int (&after)[32][2], int left, int right) {
        auto &ahead = pending[id];
        if (onset)
            ahead = 0;
        if (ahead + 32 > size)
            return;
        for (unsigned n = 0; n < 32; n++) {
            auto &dest = mix[(head + ahead + n) & (size - 1)];
            dest.left += int((std::int64_t(after[n][0] - before[n][0]) * left) >> 15);
            dest.right += int((std::int64_t(after[n][1] - before[n][1]) * right) >> 15);
        }
        ahead += 32;
    }
    unsigned render(std::int16_t *out) {
        fraction += 32;
        unsigned n = fraction / last;
        fraction %= last;
        for (unsigned i = 0; i < n; i++) {
            auto &sample = mix[head++ & (size - 1)];
            out[2 * i] = std::int16_t(std::clamp(sample.left, -32768, 32767));
            out[2 * i + 1] = std::int16_t(std::clamp(sample.right, -32768, 32767));
            sample = {};
        }
        for (auto &ahead : pending)
            ahead -= std::min(ahead, n);
        return n;
    }
    bool busy() const {
        return std::any_of(std::begin(pending), std::end(pending), [](unsigned n) { return n != 0; });
    }
};
inline Effects effects;
} // namespace music
