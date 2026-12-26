#pragma once
#include "session.hpp"

namespace bianca {
// Keep the save record, character definition, field slot and render model
// separate. A guest may appear in the field before joining the party.
enum class Character : uint16_t {
    hero,
    father,
    bianca,
    fairy,
    prince,
    flora,
    son,
    daughter,
    sancho,
    soldier
};
// Costume aliases used by the actor lookup. The original selector stays
// available for a costume-specific rule. A shared appearance is not a name.
constexpr unsigned baseAppearance(unsigned model) {
    switch (model) {
    case 49:
    case 53:
    case 63:
    case 64:
    case 122:
        return 0;
    case 55:
    case 56:
    case 66:
        return 67;
    case 57:
    case 58:
    case 86:
        return 74;
    case 68:
        return 69;
    case 70:
        return 71;
    case 50:
    case 73:
    case 100:
        return 51;
    case 54:
    case 128:
        return 65;
    case 59:
        return 60;
    case 88:
        return 52;
    default:
        return model;
    }
}

struct Identity {
    uint16_t record, character;
    std::string_view name;
    bool is(Character id) const { return character == uint16_t(id); }
};
enum class Role { unknown, companion, transport, stageObject, resident, guest };
enum class Interaction { none, engaging, engaged };
struct Participant {
    Actor actor;
    Role role{};
    uint32_t formation{}, animation{}, task{};
    std::optional<Identity> member;
    Interaction interaction{};
    bool attached{}; // part of the field scene, not a screen visibility test
};
struct Field {
    Stamp stamp;
    std::array<Participant, 256> cast{};
    unsigned count{};
    bool freeMovement{};
    std::span<const Participant> actors() const { return {cast.data(), count}; }
    const Participant *actor(unsigned index) const { return index < count ? &cast[index] : nullptr; }
    const Participant *member(unsigned record) const {
        for (const auto &p : actors())
            if (p.member && p.member->record == record)
                return &p;
        return nullptr;
    }
    const Participant *find(Character id) const {
        const Participant *result = nullptr;
        for (const auto &p : actors()) {
            if (!p.member || !p.member->is(id))
                continue;
            if (result)
                return nullptr;
            result = &p;
        }
        return result;
    }
    const Participant *contact() const {
        const Participant *found = nullptr;
        for (const auto &p : actors()) {
            if (p.interaction == Interaction::none)
                continue;
            if (found)
                return nullptr;
            found = &p;
        }
        return found;
    }
};

struct Movement {
    std::array<float, 3> delta{};
    bool animationChanged{};
};
// Only compare consecutive samples of the same participant. A pose delta
// also includes scripted travel and does not imply input or a collision.
inline std::optional<Movement> movement(const Field &from, const Field &to, unsigned index) {
    auto *a = from.actor(index), *b = to.actor(index);
    if (!from.stamp.generation || from.stamp.generation != to.stamp.generation ||
        from.stamp.tick + 1 != to.stamp.tick || !a || !b || a->actor.instance != b->actor.instance ||
        a->actor.model != b->actor.model || a->actor.slot != b->actor.slot || a->formation != b->formation ||
        a->member.has_value() != b->member.has_value() ||
        (a->member &&
         (a->member->record != b->member->record || a->member->character != b->member->character)) ||
        !a->actor.pose.valid || !b->actor.pose.valid)
        return {};
    Movement m;
    for (unsigned i = 0; i < 3; ++i)
        m.delta[i] = b->actor.pose.xyz[i] - a->actor.pose.xyz[i];
    m.animationChanged = a->animation != b->animation;
    return m;
}
} // namespace bianca
