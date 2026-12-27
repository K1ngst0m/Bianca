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

struct Schedule {
    // Give slower scenes more time to reach the compositor. Increase the
    // allowance only after a late submit and retire it gradually on time.
    std::atomic<int> allowance{4000};
    int budget() const { return allowance.load(std::memory_order_relaxed); }
    void feedback(int late) {
        int us = budget();
        if (late > 300) us += late > 1000 ? 450 : 150;
        else us -= 8;
        allowance.store(us < 4000 ? 4000 : us > 16000 ? 16000 : us, std::memory_order_relaxed);
    }

    // The graphics queue allows two pictures in flight plus the producer.
    std::atomic<Clock::duration::rep> edge[4]{};

    void post(std::uint32_t frame, Clock::time_point time) {
        edge[frame % 4].store(time.time_since_epoch().count(), std::memory_order_release);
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
