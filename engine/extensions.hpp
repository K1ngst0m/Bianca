#pragma once
#include "outcome.hpp"
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

namespace bianca {
// For a trusted host on the simulation thread. Non-default player
// assists take precedence over any other multiplier in that channel.
void support(Rewards);

// A snapshot, not a callback into the live simulation. Can run on shutdown
// with the card locked. It may only publish immutable, digest-bound data in
// its own store. It must never call back into the game or the card writer.
struct LogDraft {
    const unsigned slot;
    explicit LogDraft(unsigned slot) : slot(slot) {}
    virtual ~LogDraft() = default;
    virtual bool prepare(std::string_view disc, std::span<const uint8_t> log) const = 0;
};
void stage(std::shared_ptr<const LogDraft>);
} // namespace bianca
