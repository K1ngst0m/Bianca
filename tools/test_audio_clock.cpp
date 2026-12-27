// c++ -std=c++20 -O2 -I "$host" tools/test_audio_clock.cpp "$host/stretch.cpp"
// No game or audio device. The output must be a contiguous copy, including
// across the moment a frame misses its deadline while saving.
#include "stretch.hpp"
#include "../pc/presentation.hpp"
#include <array>
#include <cassert>
#include <cstdint>
#include <vector>

static void transition(int block, int perFrame, int delayMs) {
    ps2sound::SoundPipe pipe;
    std::vector<std::int16_t> source, output(block * 2);
    std::size_t played = 0;
    int callback = 0;
    constexpr double rate = ps2sound::kRate;
    for (int frame = 0; frame < 240; ++frame) {
        // The game normally supplies a frame in bursts of 32 samples.
        // Skip one scheduling deadline and let it catch up afterwards.
        int at = frame * perFrame + (frame == 120 ? delayMs * 48 : 0);
        while (callback <= at) {
            pipe.render(output.data(), block, callback / rate);
            callback += block;
            if (!played && pipe.stats().played == 0) continue;
            assert(played + output.size() <= source.size());
            for (auto sample : output) assert(sample == source[played++]);
        }
        for (int j = 0; j < perFrame; j += 32) {
            std::array<std::int16_t, 64> packet;
            for (auto &sample : packet) {
                sample = static_cast<std::int16_t>(source.size() * 37 + 1);
                source.push_back(sample);
            }
            pipe.push(packet.data(), 32, at / rate);
        }
        pipe.frame(at / rate);
        pipe.note_wait((perFrame - 320) / rate);
    }
    auto stats = pipe.stats();
    assert(played && !stats.dry && !stats.dropped && !stats.stretched);
}
// The first title frame can miss its deadline by 27 ms. Simulate
// slightly fast callbacks, then let the next cheap frame catch up.
static void coldTitle(int block, int hz, int phase) {
    ps2sound::PipeConfig config;
    config.pace_ms = 100. + block / 48.;
    ps2sound::SoundPipe pipe(config);
    std::array<std::int16_t, 2048> out{};
    std::array<std::int16_t, 64> packet{};
    double at = 0, next = 0, callback = phase * .001;
    for (int frame = 0; frame < 720; ++frame) {
        at = std::max(next, at) + (frame == 572 ? .027 : .0005);
        while (callback <= at) {
            pipe.render(out.data(), block, callback);
            callback += block / (48000. * 1.015);
        }
        for (int j = 0; j < 48000 / hz; j += 32)
            pipe.push(packet.data(), 32, at);
        pipe.frame(at);
        next += (1 + presentation::clockTrim(pipe.queued_ms(), 100.)) / hz;
        pipe.note_wait(std::max(0., next - at));
    }
    const auto s = pipe.stats();
    assert(s.played && !s.dry && !s.dropped && !s.stretched);
}

static void handoff() {
    ps2sound::PipeConfig config;
    config.stretch = false;
    ps2sound::SoundPipe pipe(config);
    std::array<std::int16_t, 2048> block{};
    pipe.push(block.data(), 1024, 0.);
    pipe.push(block.data(), 320, 0.);
    const auto split = pipe.submitted();
    pipe.push(block.data(), 1024, 0.);
    pipe.render(block.data(), 1024, 0.);
    assert(pipe.overlay_frames(split, 1024) == 0);
    pipe.render(block.data(), 1024, .021);
    assert(pipe.overlay_frames(split, 1024) == 704);
    pipe.push(block.data(), 1024, .040);
    pipe.render(block.data(), 1024, .043);
    assert(pipe.overlay_frames(split, 1024) == 1024);
}

int main() {
    handoff();
    for (int block : {512, 1024})
        for (int hz : {50, 60})
            for (int phase : {0, 5, 9, 15, 20})
                coldTitle(block, hz, phase);
    for (int block : {512, 1024})
        for (int samples : {800, 960})
            for (int delay : {0, 14, 16})
                transition(block, samples, delay);
}
