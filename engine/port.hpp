#pragma once
#include "session.hpp"
#include "battle.hpp"
#include "sound.hpp"
#include <optional>

namespace bianca {
// The existing VM owns time and card writes. A client is called synchronously
// on its simulation thread once the controller sample is final for this tick.
struct Pad {
    uint16_t buttons{};
    std::array<uint8_t, 4> axes{128, 128, 128, 128}; // right X/Y, left X/Y
    uint8_t l2 = 255, r2 = 255;
    bool connected = true;
    bool operator==(const Pad &) const = default;
};

enum class Intent { sample, accept, back, advance };
enum class Status { accepted, stale, wrongOwner, held, busy, readOnly, invalid };
struct Request {
    Stamp source;
    Intent intent;
    Pad sample{};
    uint16_t window{};
    int16_t row{-1};
};

// A response applies to the following latch. A raw sample is complete,
// including the release. A typed choice is a one-latch pulse.
class Reply {
    const View &current;
    bool writable;
    std::optional<Pad> pending;

  public:
    Reply(const View &view, bool enabled) : current(view), writable(enabled) {}
    Status submit(const Request &request) {
        if (!writable)
            return Status::readOnly;
        if (!current.stamp.generation || request.source != current.stamp)
            return Status::stale;
        if (pending)
            return Status::busy;
        uint16_t button = 0;
        switch (request.intent) {
        case Intent::sample:
            pending = request.sample;
            return Status::accepted;
        case Intent::advance:
            if (current.owner != Owner::dialogue || current.focus() || current.message.state != 2)
                return Status::wrongOwner;
            button = 0x2000;
            break;
        case Intent::accept:
        case Intent::back: {
            auto *panel = current.focus();
            const bool battle = request.intent == Intent::accept && current.battleCommand();
            if (!panel || (!battle && current.owner != Owner::command && current.owner != Owner::service))
                return Status::wrongOwner;
            if (panel->window != request.window || panel->cursor != request.row)
                return Status::stale;
            button = request.intent == Intent::back ? 0x4000 : 0x2000;
            break;
        }
        default:
            return Status::invalid;
        }
        if (current.pad & button)
            return Status::held;
        pending = Pad{button};
        return Status::accepted;
    }
    Pad next() const { return pending.value_or(Pad{}); }
};

struct Sample {
    std::array<Pad, 4> pads;
    unsigned count;
    Playback playback{};
    CardStatus card{};
    Combat combat{};
};
struct Client {
    unsigned major = api_major, minor = api_minor, required = 0;
    bool controls = false;
    virtual void step(const Session &, const Sample &, Reply &) = 0;
    virtual ~Client() = default;
};

// Install before boot or from the simulation thread while it is suspended.
// Disconnect with nullptr before destroying the client. A new connection gets
// a full snapshot at the next tick. The player never needs a connected client.
void connect(Client *);
} // namespace bianca
