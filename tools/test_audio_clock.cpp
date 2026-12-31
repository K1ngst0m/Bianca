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

// During a restore the producer is blocked by the rollback copy and
// state validation. Check the actual samples, not only the dry counter.
static void restore(int block) {
    ps2sound::SoundPipe pipe;
    std::vector<int16_t> pcm(2*6000, 2700);
    pipe.push(pcm.data(), 5500, 0.);
    double t=0;
    for (int i=0; i<30; ++i) {
        if (t >= .15) pipe.push(pcm.data(), block, t);
        pipe.render(pcm.data(),block,t,nullptr,t<.15);
        for (int j=0; j<block*2; ++j) assert(pcm[j] > 0);
        t += double(block)/48000;
    }
    auto stats=pipe.stats();
    assert(!stats.dropped && !stats.silence && !stats.dry);
}

// A paused menu stops the producer. Leave the queued PCM in place until
// play resumes, including for the non-stretching device path.
static void menu(int block, bool stretch, bool seek) {
    ps2sound::PipeConfig config;
    config.stretch = stretch;
    ps2sound::SoundPipe pipe(config);
    std::vector<int16_t> source(12000, 9600), out(2 * block);
    pipe.push(source.data(), 6000, 0.);
    pipe.render(out.data(), block, 0.);
    assert(out.back() == 9600);
    const auto before = pipe.queued_ms();
    pipe.pause(true);
    for (int i = 1; i <= 90; ++i) {
        pipe.render(out.data(), block, i * block / 48000.);
        assert((i == 1 ? out.front() > 9500 : out.front() == 0) && out.back() == 0);
        assert(pipe.queued_ms() == before);
    }
    assert(pipe.stats().paused == 90u * block);
    if (seek) {
        pipe.flush();
        pipe.render(out.data(), block, 2.);
        assert(pipe.queued_ms() == 0);
        source.assign(12000, -9600);
        pipe.push(source.data(), 6000, 2.);
    }
    pipe.pause(false);
    pipe.render(out.data(), block, 2.01);
    assert(out.front() > -100 && out.front() < 100);
    assert(out.back() == (seek ? -9600 : 9600));
    auto stats = pipe.stats();
    assert(!stats.dropped && !stats.silence && !stats.dry);
    // With the pause released a real underrun must still be reported.
    for (int i = 0; i < 30; ++i)
        pipe.render(out.data(), block, 3. + i * block / 48000.);
    assert(pipe.stats().dry == 1 && pipe.stats().silence > 0);
}

int main() {
    handoff();
    restore(512);
    restore(1024);
    for (int block : {512, 1024})
        for (bool stretch : {false, true})
            for (bool seek : {false, true})
                menu(block, stretch, seek);
    for (int block : {512, 1024})
        for (int hz : {50, 60})
            for (int phase : {0, 5, 9, 15, 20})
                coldTitle(block, hz, phase);
    for (int block : {512, 1024})
        for (int samples : {800, 960})
            for (int delay : {0, 14, 16})
                transition(block, samples, delay);
}
