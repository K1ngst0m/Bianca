#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

// Give the renderer the clock edge for this field. The guest alternates a
// complete scene with a very cheap field. Presenting either as soon as the
// CPU finishes can put two pictures in one compositor refresh.
namespace presentation {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

// Recover the callback reserve before a heavy frame. A slow linear
// response on both sides lets even a slightly fast output device keep
// the queue a full callback below target, triggering needless stretches.
constexpr double clockTrim(double waiting, double target) {
    double error = (waiting - target) / target;
    return std::clamp(error * (error < 0 ? .25 : .075), -.025, .01);
}

// Absorb a missed deadline with the next cheap field. Throwing away all
// the debt after a brief stall makes the producer sleep through recovery.
// A load or pause starts a fresh cadence instead of a burst of late frames.
constexpr std::uint64_t nextTick(std::uint64_t last, std::uint64_t now, std::uint64_t period, bool realtime) {
    if (!last || now >= last + (realtime ? 4 : 2) * period) return now;
    return last + period;
}

// Restored VRAM contains the old front page and the game has already
// prepared its next draw. Wait for the page built with the new camera,
// without delaying simulation, input or audio. The load barrier drains
// the render queue before restore(), then only the renderer updates it.
struct RestoredView {
    unsigned fields = 0, ready = 0;
    bool wide = false, projected = false;
    static bool matches(float x, float y, bool wide) {
        // The field, overworld and battle projections have X/Y of
        // 0.75–0.78 at 4:3, multiplied by 3/4 at 16:9.
        return y > 0 && (wide ? x > .54f * y && x < .61f * y : x > .72f * y && x < .81f * y);
    }
    void restore(float x, float y, bool target) {
        *this = {};
        wide = target;
        if (matches(x, y, !wide)) fields = 8;
    }
    void view(float x, float y) {
        if (!fields) return;
        --fields;
        projected = matches(x, y, wide);
    }
    void draw(unsigned bp) {
        if (fields && projected && (bp == 0 || bp == 4096)) ready |= 1u << (bp >> 12);
    }
    bool hold(unsigned bp) {
        if (!fields) return false;
        if ((bp == 0 || bp == 4096) && !(ready & (1u << (bp >> 12)))) return true;
        fields = 0;
        return false;
    }
};
inline RestoredView restoredView;

// A field may be skipped or presented later on the submit worker. Only
// the window thread samples the counter, once per title update.
class PresentCounter {
    std::atomic<std::uint64_t> frames{0};

public:
    void record() { frames.fetch_add(1, std::memory_order_relaxed); }
    double sample(double seconds) {
        return static_cast<double>(frames.exchange(0, std::memory_order_relaxed)) / seconds;
    }
};
inline PresentCounter presents;

struct Schedule {
    // Give slower scenes more time to reach the compositor. Increase the
    // allowance only after a late submit and retire it gradually on time.
    static constexpr int baseUs = 4000;
    std::atomic<int> allowance{baseUs};
    int budget() const { return allowance.load(std::memory_order_relaxed); }
    void feedback(int late) {
        int us = budget();
        if (late > 300) us += late > 1000 ? 450 : 150;
        else us -= 8;
        allowance.store(us < baseUs ? baseUs : us > 16000 ? 16000 : us, std::memory_order_relaxed);
    }

    // The graphics queue allows two pictures in flight plus the producer.
    std::atomic<Clock::duration::rep> edge[4]{};
    bool measured = false; // producer only

    void post(std::uint32_t frame, Clock::time_point time) {
        // A held picture can leave its slot unconsumed. Also overwrite
        // that slot on unpaced frames, including while fast-forwarding.
        if (time == Clock::time_point{}) {
            measured = false;
            allowance.store(baseUs, std::memory_order_relaxed);
        }
        edge[frame % 4].store(time.time_since_epoch().count(), std::memory_order_release);
    }
    // Synchronous renderers (including field models) draw before sleeping.
    // A separate render queue presents one tick behind the producer.
    Clock::time_point deadline(Clock::time_point now, double elapsed, double period, bool threaded) {
        if (elapsed >= 4 * period) return {}; // The clock will restart after a pause or load.
        // Use the first full field's actual cost to align the following
        // light fields. Never extend this field or learn a loading stall.
        if (!threaded && !measured && elapsed >= .004 && elapsed < 2 * period) {
            measured = true;
            allowance.store(std::min(12000, int(elapsed * 1e6)), std::memory_order_relaxed);
        }
        // The submit worker owns one slot. Release a ready picture just
        // before the next tick starts its heavy work instead of holding
        // that slot into the next tick. Keep any extra time learned from
        // late submits. Synchronous rendering uses the current tick.
        constexpr double base = baseUs * 1e-6;
        const auto phase = threaded ? period - .001 - base : 0.;
        const auto left = std::chrono::duration<double>(phase + budget() * 1e-6 - elapsed);
        return now + std::chrono::duration_cast<Clock::duration>(left);
    }
    Clock::time_point take(std::uint32_t frame) {
        return Clock::time_point(Clock::duration(edge[frame % 4].exchange(0, std::memory_order_acquire)));
    }
};
inline Schedule schedule;

inline void wait(Clock::time_point target) {
    if (target == Clock::time_point{}) return;
    auto now = Clock::now();
    if (target > now + 37ms || target < now - 35ms) return;
    schedule.feedback(int(std::chrono::duration_cast<std::chrono::microseconds>(now - target).count()));
    if (target > now) std::this_thread::sleep_until(target);
}
} // namespace presentation

// Entries are appended in a ring. Before wrapping, the oldest entry can
// be behind the write head. Only evict it if this allocation reaches it.
// When wrapping, the caller first retires any entries in the unused tail.
namespace upload_cache {
constexpr bool overlaps(std::uint32_t head, std::uint32_t words, std::uint32_t oldest) {
    return oldest >= head && oldest - head < words;
}
} // namespace upload_cache
