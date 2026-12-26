#pragma once
#include "sound.hpp"
#include <algorithm>

namespace bianca::detail {
// Simulation thread only. The borrowed spans expire at the next mutation.
// Never replay partial queues after overflow, reset, or a late connection.
class SoundCapture {
    std::array<Cue, 1024> pending{};
    std::array<Channel, 48> channels{};
    unsigned used = 0;
    bool gap = true;

  public:
    void reset() {
        used = 0;
        gap = true;
    }
    void note(uint64_t tick, unsigned channel, CueKind kind) {
        if (gap)
            return;
        if (used == pending.size() || channel >= channels.size() || (used && pending[used - 1].tick > tick)) {
            reset();
            return;
        }
        pending[used++] = {tick, uint8_t(channel), kind};
    }
    template <class Cores> Playback sample(uint64_t tick, const Cores &cores) {
        const auto &voices = cores[0].voices;
        const bool paired = voices[0].ssa == 0x2808 && voices[1].ssa == 0xa808;
        for (unsigned i = 0; i < channels.size(); i++) {
            const auto &v = cores[i / 24].voices[i % 24];
            auto &out = channels[i];
            out = {Channel::Phase(v.phase), v.key_on, uint16_t(std::min<unsigned>(0x3fff, v.pitch)), {}};
            if (paired && i < 2 && out.phase != Channel::Phase::silent && !out.pending) {
                auto offset = unsigned(v.block[0] - v.ssa);
                if (offset < 0x8000 && !(offset % 8) && (v.position >> 12) < 28)
                    out.ringFrame = offset / 8 * 28 + (v.position >> 12);
            }
        }
        if (used && pending[used - 1].tick > tick)
            reset();
        Playback result{tick, channels, {pending.data(), used}, gap};
        gap = false;
        used = 0;
        return result;
    }
};
} // namespace bianca::detail
