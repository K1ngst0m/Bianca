#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace bianca {
// A persistent roster record identifies a member of one adventure log.
// A field actor can be rebound independently of this record.
struct Member {
    uint16_t record;
    std::string_view name;
    uint32_t level, maxHp, hp, maxMp, mp, experience;
    std::array<uint16_t, 12> items;
};
struct Stream {
    int32_t request{}, track{};
    uint32_t status{};
    std::optional<int32_t> waitingFor;
    std::optional<bool> awaitingStart;
    bool operator==(const Stream &) const = default;
};
struct Clock {
    enum class Phase { day, night, dawn, dusk };
    unsigned tick;
    Phase phase;
    bool running, consistent;
};
struct Camera {
    std::array<float, 3> forward, eye;
};
struct Fade {
    uint64_t submitted{};
    std::optional<unsigned> amount; // 0..128, without a guessed value on load
};
struct Presentation {
    std::optional<Camera> camera;
    Fade queued, visible;
};

struct Board {
    unsigned flags;
    std::array<float, 16> transform;
};
struct Sail {
    unsigned model, motion, mode;
    float clock;
    std::optional<std::array<float, 4>> weights;
};
struct Rig {
    std::array<Sail, 2> sails;
    std::array<Board, 3> boards;
};
} // namespace bianca
