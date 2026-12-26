#pragma once
#include "travel.hpp"
#include "memory.hpp"
namespace bianca::detail {
// On the world map the field name still identifies the last doorway.
// The live terrain bank identifies the realm, including both fairy seasons.
inline std::optional<Realm> worldRealm(Memory m) {
    switch (m.worldLayer()) {
    case 0: return Realm::surface;
    case 1:
    case 3: return Realm::fairy;
    case 2: return Realm::dark;
    default: return {};
    }
}

inline std::optional<Itinerary> itinerary(Memory m) {
    auto p = m.word(0x7b50a0);
    if (p < 0x480000 || p > m.bytes.size() - 316 || (p & 3))
        return {};
    Itinerary r;
    if (m.word(0x7b7810) > 1)
        return {};
    r.world = m.word(0x7b7810) == 1;
    r.count = m.bytes[p + 41];
    r.index = m.bytes[p + 42];
    if (r.count > r.path.size() || r.index > r.count || m.bytes[p + 40] > 1 || m.bytes[p + 236] > 1 ||
        m.bytes[p + 237] > 1)
        return {};
    auto valid = [](auto &point) {
        return std::all_of(point.begin(), point.end(), [](float x) { return std::isfinite(x); });
    };
    for (unsigned j = 0; j < r.count; ++j) {
        r.path[j] = m.read<Itinerary::Point>(p + 44 + 12 * j);
        if (!valid(r.path[j]))
            return {};
    }
    r.running = m.bytes[p + 40];
    if (m.bytes[p + 236]) {
        r.pending = m.read<Itinerary::Point>(p + 240);
        if (!valid(*r.pending) || m.read<float>(p + 252) != 1)
            return {};
    }
    r.exitChecks = m.bytes[p + 237];
    r.controlReleased = m.word(p + 308) & 2;
    r.keepXZ = m.bytes[p + 312] & 1;
    r.keepHeight = m.bytes[p + 312] & 2;
    r.contactMode = m.bytes[p + 312] & 4;
    return r;
}
inline std::optional<TravelEvent> returnTarget(Memory m, unsigned p, TravelEvent::Kind k) {
    auto name = TravelEvent::key(m.string(p, 12, true));
    if (!name)
        return {};
    auto at = m.read<Itinerary::Point>(p + 16);
    for (float x : at)
        if (!std::isfinite(x))
            return {};
    return TravelEvent{k, *name, at, m.bytes[p + 12], m.bytes[p + 13]};
}
inline bool readTravel(Memory m, const Story &s, Travel &out) {
    if (!s.stamp.generation)
        return false;
    std::array<bool, 20> seen{};
    for (unsigned i = 0; i < out.menu.size(); ++i) {
        auto index = m.bytes[0x6b18e0 + i];
        if (index >= seen.size() || seen[index])
            return false;
        seen[index] = true;
        auto p = m.word(0x6b1890 + 4 * index);
        if (p < 0x6d0000 || p >= 0x6e0000)
            return false;
        auto &stop = out.menu[i];
        stop.id = Destination(index);
        stop.name = m.string(p, 48, true);
        if (stop.name.empty())
            return false;
        stop.unlocked = *s.test(stop.flag());
    }
    for (unsigned j = 0; j < out.pins.size(); ++j) {
        auto p = 0x6e4970 + 8 * j, point = 0x6e7530 + 6 * j;
        unsigned id = m.bytes[p], expected = j < 56 ? j + 1 : j < 61 ? j + 15 : j + 20;
        auto name = m.word(p + 4);
        if (id != expected || m.bytes[point] != id || name < 0x6e4000 || name >= 0x6e4970)
            return false;
        auto &pin = out.pins[j];
        pin.id = id;
        pin.pattern = m.string(name, 24, true);
        if (pin.pattern.empty())
            return false;
        pin.x = m.read<int16_t>(point + 2);
        pin.y = m.read<int16_t>(point + 4);
        pin.icon = m.read<int8_t>(point + 1);
        pin.discovered = *s.test(pin.flag());
    }
    std::memcpy(out.explored.data(), s.banks.data() + 3344, 96);
    out.leader = itinerary(m);
    out.remembered = TravelEvent::stop(m.half(0x72e5f0 + 144));
    out.trail.reset();
    unsigned party = m.bytes[0x8e5600];
    if (out.leader && party && party <= 9) {
        PartyTrail t;
        t.partySize = party;
        unsigned address = 0x7ae370 + 26432;
        auto read = [&](auto &points) {
            for (auto &p : points) {
                p = m.read<PartyTrail::Point>(address);
                // Point commands write XYZ before the next refresh fills W.
                if (!std::all_of(p.begin(), p.end(), [](float x) { return std::isfinite(x); }))
                    return false;
                address += 16;
            }
            return true;
        };
        if (read(t.history) && read(t.followers))
            out.trail = t;
    }
    out.regular = returnTarget(m, 0x9c30e0, TravelEvent::Kind::setReturn);
    out.useOverride.reset();
    out.once.reset();
    if (m.bytes[0x7057cc] <= 1) {
        out.useOverride = bool(m.bytes[0x7057cc]);
        if (*out.useOverride)
            out.once = returnTarget(m, 0x9c3410, TravelEvent::Kind::overrideReturn);
    }
    out.stamp = s.stamp;
    return true;
}
} // namespace bianca::detail
