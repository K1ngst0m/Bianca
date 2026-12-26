#pragma once
#include "field.hpp"
#include "memory.hpp"

namespace bianca::detail {
inline std::optional<Identity> identity(Memory m, unsigned record) {
    if (record >= 256)
        return {};
    auto p = 0x788030 + record * 348;
    if (m.half(p + 56) != record)
        return {};
    return Identity{uint16_t(record), m.half(p + 54), m.string(p + 58, 12, true)};
}
inline std::optional<Identity> formationMember(Memory m, unsigned rank) {
    if (m.word(0x799df0) > 8 || rank >= 4 || rank >= m.word(0x799df4) || m.word(0x799df4) > 4 ||
        m.word(0x799df4) > m.word(0x799df0))
        return {};
    const unsigned d = m.word(0x799db0 + rank * 4) - 0x788030;
    if (d % 348 || d / 348 >= 256)
        return {};
    for (unsigned i = 0; i < m.word(0x799df4); ++i)
        if (i != rank && m.word(0x799db0 + i * 4) == m.word(0x799db0 + rank * 4))
            return {};
    return identity(m, d / 348);
}
inline bool attached(Memory m, unsigned p, Scene scene) {
    // The pose begins 640 bytes into the actor. Advancing 352 more
    // would select the next actor and drop the last resident.
    const auto link = m.word(p - 640);
    return link >= 0x480000 && link <= 0x1ffffec && !(link & 3) && m.word(link + 12) == link &&
           m.word(link + 16) == (scene == Scene::world ? 0x72cf80 : 0x72b880);
}
inline Interaction interaction(Memory m, unsigned p) {
    if (m.word(p + 284) != 11 || !(m.word(p + 324) & 0x4000))
        return Interaction::none;
    switch (m.word(p + 332)) {
    case 8:
        return Interaction::engaging;
    case 9:
        return Interaction::engaged;
    default:
        return Interaction::none;
    }
}
inline bool readField(Memory m, const View &view, Field &out) {
    unsigned count = m.word(0x7fb7b8);
    if (!count || count > out.cast.size())
        return false;
    for (unsigned i = 0; i < count; ++i) {
        const auto p = 0x7b7b00 + i * 992;
        auto &a = out.cast[i];
        a.actor = i < view.actors.size()
                      ? view.actors[i]
                      : Actor{m.pose(p), i, m.word(p + 288), m.word(p + 324), m.word(p + 296), 0};
        a.formation = m.word(p + 284);
        a.animation = m.word(p + 292);
        a.task = m.word(p + 332);
        a.attached = attached(m, p, view.scene);
        if (a.formation == 10)
            a.role = Role::stageObject;
        if (a.formation == 11)
            a.role = Role::resident;
        if (a.attached && view.scene == Scene::field)
            a.interaction = interaction(m, p);
    }
    out.count = count;
    out.freeMovement = view.owner == Owner::movement && (view.field_mask & 3) == 3 && m.half(0x7451f8) == 0 &&
                       view.message.state == 0 && (view.loading.empty() || view.loading == view.map);
    // Resolve each formation slot through the live index table. Slots need
    // not be adjacent in the scene array. A carriage adds two non-members.
    auto slot = [&](unsigned rank) -> Participant * {
        const auto index = m.half(rank ? 0x7fbd96 + rank * 2 : 0x7fb7dc);
        if (index >= count || out.cast[index].formation != rank)
            return nullptr;
        return &out.cast[index];
    };
    auto *horse = slot(1), *cart = slot(2);
    bool wagon = horse && cart && horse->actor.model == 62 && cart->actor.model == 61;
    if (wagon)
        horse->role = cart->role = Role::transport;
    for (unsigned i = 0; i < 8; ++i) {
        auto *a = slot(i);
        if (!a || a->role == Role::transport)
            continue;
        const auto rank = wagon && i ? i - 2 : i;
        if (auto record = formationMember(m, rank)) {
            a->member = record;
            a->role = Role::companion;
        } else if (rank >= m.word(0x799df4))
            a->role = Role::guest;
    }
    out.stamp = view.stamp;
    return true;
}
} // namespace bianca::detail
