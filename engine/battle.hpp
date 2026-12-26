#pragma once
#include "outcome.hpp"
#include "session.hpp"

namespace bianca {
// Counts describe the host's single card writer over the process lifetime.
// A guest page write, a successful file replacement and a saved adventure
// log are different observations.
struct CardStatus {
    bool present{}, dirty{};
    uint64_t reads{}, writes{}, erases{}, commits{}, failures{};
};
struct Tally {
    Outcome base, applied;
    bool operator==(const Tally &) const = default;
};
struct VitalChange {
    enum class Side { party, enemy };
    Side side;
    uint32_t record; // roster record or encounter-local enemy slot
    uint32_t previous, hp;
};
struct Combat {
    std::span<const VitalChange> changes;
    std::optional<Tally> victory;
    bool overflow{};
};

namespace detail {
// Compare consecutive samples only. A missing actor, a group change and a
// restore never count as damage. Do not infer an attacker from the HP delta.
class BattleLog {
    struct Entry {
        uint32_t slot, group, hp;
        VitalChange::Side side;
    };
    std::array<Entry, 16> last{};
    std::array<VitalChange, 16> changes{};
    Stamp prior{};
    unsigned used{};
    std::optional<Tally> tally;
    bool overflow = false;

  public:
    void reset() {
        used = 0;
        prior = {};
        tally.reset();
        overflow = false;
    }
    void award(Tally value) {
        if (tally)
            overflow = true;
        else
            tally = value;
    }
    Combat sample(const View &v) {
        unsigned count = 0, next = 0;
        std::array<Entry, 16> now{};
        if (v.stamp.generation != prior.generation || v.stamp.tick != prior.tick + 1)
            used = 0;
        auto visit = [&](Entry e) {
            if (next == now.size()) {
                overflow = true;
                return;
            }
            now[next++] = e;
            for (unsigned i = 0; i < used; ++i) {
                auto p = last[i];
                if (p.side == e.side && p.slot == e.slot && p.group == e.group && p.hp != e.hp) {
                    changes[count++] = {e.side, e.slot, p.hp, e.hp};
                    break;
                }
            }
        };
        if (v.scene == Scene::battle) {
            for (const auto &p : v.party)
                visit({p.record, 0, p.hp, VitalChange::Side::party});
            for (const auto &e : v.enemies)
                visit({e.slot, e.group, e.hp, VitalChange::Side::enemy});
        }
        prior = v.stamp;
        used = next;
        last = now;
        Combat out{{changes.data(), count}, tally, overflow};
        tally.reset();
        overflow = false;
        return out;
    }
};
} // namespace detail
} // namespace bianca
