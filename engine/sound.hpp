#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace bianca {
// Timestamped requests in the sound processor's clock domain. A release
// request may cancel a pending start. It does not imply immediate silence.
enum class CueKind : uint8_t { keyOn, keyOff, loop, end };
struct Cue {
    uint64_t tick;
    uint8_t channel;
    CueKind kind;
};
struct Channel {
    enum class Phase : uint8_t { silent, attack, decay, sustain, release };
    Phase phase{};
    bool pending{};
    uint16_t pitch{}; // 4096 = one input sample per 48 kHz output sample
    // For the verified streaming pair only. A ring offset is not elapsed song time.
    std::optional<uint32_t> ringFrame;
};
struct Playback {
    static constexpr unsigned ticksPerSecond = 36864000;
    uint64_t tick{};
    std::span<const Channel> channels;
    std::span<const Cue> cues;
    bool discontinuity{};
};
} // namespace bianca
