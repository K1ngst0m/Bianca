#pragma once
#include "supplies.hpp"
#include "item_table.hpp"

namespace bianca::detail {
inline std::optional<Exhibition> readExhibition(Memory m, const Supplies &out) {
    constexpr unsigned base = 0x79b320, catalog = 0x6b56e0;
    Exhibition e;
    e.rating = m.bytes[base + 4] >> 4;
    e.floors = m.read<decltype(e.floors)>(base + 8);
    if (e.rating > 5 || m.read<int16_t>(catalog + 10 * e.catalog.size()) != -1)
        return {};
    std::array<bool, Rules::itemCount> seen{};
    for (unsigned j = 0; j < e.catalog.size(); ++j) {
        auto p = catalog + 10 * j;
        auto id = m.half(p);
        if (!id || id >= seen.size() || seen[id])
            return {};
        seen[id] = true;
        e.catalog[j] = {id, m.read<int16_t>(p + 2), m.read<int8_t>(p + 4), m.read<int8_t>(p + 5),
                        m.read<int8_t>(p + 6)};
        if (out.count(id))
            ++e.carriedKinds;
    }
    if (!e.assess())
        return {};
    // The collection challenge has its own mutable arrangement and mask.
    // Missing entries cannot satisfy an occupied slot.
    for (unsigned j = 0; j < 30; ++j) {
        if (m.bytes[0x6dd090 + j] == 255)
            continue;
        auto k = m.bytes[0x6dd070 + j];
        if (k >= e.catalog.size()) {
            e.collectionComplete = false;
            return e;
        }
        auto id = e.catalog[k].item;
        if (!e.displayed(id) && !(id == 232 && e.displayed(233))) {
            e.collectionComplete = false;
            return e;
        }
        if (out.count(id) || (id == 232 && out.count(233)))
            continue;
        for (unsigned row = 0; row < 210; ++row) {
            auto p = 0x788030 + 348 * row;
            if (!m.bytes[p])
                continue;
            for (unsigned j = 0; j < 12; ++j)
                if (m.half(p + 264 + 2 * j) == id) {
                    e.collectionComplete = false;
                    return e;
                }
        }
    }
    e.collectionComplete = true;
    return e;
}
inline bool readSupplies(Memory m, std::span<const Member> team, Supplies &out) {
    out.active = m.word(0x799df4);
    out.gold = m.word(0x79ade0);
    out.casinoCoins = m.word(0x79ade8);
    out.coinLimit = m.word(0x79ade4);
    if (out.active > 4 || out.active > team.size() || out.gold > 9999999)
        return false;
    out.hasWagon = m.bytes[0x799dfc] != 0;
    auto &scene = out.scene;
    scene.reserveLocked = m.bytes[0x79add8] != 0;
    out.reserveAccessible = out.hasWagon && !scene.reserveLocked;
    scene.phase = m.word(0x705534);
    scene.equipment = m.read<decltype(scene.equipment)>(0x6b52f0);
    auto count = m.word(0x7ae370 + 296);
    if (count <= scene.companions.size()) {
        for (unsigned i = 0; i < count; ++i) {
            auto id = m.half(0x7ae370 + 304 + 2 * i);
            if (id >= 256) {
                scene.count = 0;
                break;
            }
            scene.companions[scene.count++] = id;
        }
    }
    Formation stored{};
    stored.active = m.word(0x9c30b0);
    if (stored.active && stored.active <= 4) {
        std::array<bool, 256> seen{};
        for (unsigned j = 0; j < stored.records.size(); ++j) {
            auto id = m.word(0x9c30b4 + 4 * j);
            if (id == 0xffffffffu)
                break;
            if (id >= seen.size() || seen[id]) {
                stored.size = 0;
                break;
            }
            seen[id] = true;
            stored.records[stored.size++] = id;
        }
        if (stored.active <= stored.size)
            scene.order = stored;
    }
    Formation order{};
    order.active = m.word(0x799df8);
    if (order.active && order.active <= 4 && order.active <= team.size() && m.word(0x799df0) == team.size()) {
        for (unsigned j = 0; j < team.size(); ++j) {
            auto offset = m.word(0x799dd0 + 4 * j) - 0x788030;
            if (offset % 348 || offset / 348 >= 256)
                break;
            auto record = offset / 348;
            auto end = order.records.begin() + j;
            if (std::find(order.records.begin(), end, record) != end ||
                std::none_of(team.begin(), team.end(), [=](auto &p) { return p.record == record; }))
                break;
            order.records[order.size++] = record;
        }
        if (order.size == team.size())
            out.savedOrder = order;
    }
    out.keysFromReserve = m.fieldWagon() || m.bytes[0x7b51ac];
    out.guestModels = m.read<decltype(out.guestModels)>(0x799e02);
    out.appearances = m.read<decltype(out.appearances)>(0x6e5210);
    out.heroInventoryFull = true;
    for (unsigned i = 0; i < 12; ++i)
        if (m.read<int16_t>(0x788030 + 264 + 2 * i) <= 0)
            out.heroInventoryFull = false;
    for (auto &member : team) {
        auto p = 0x788030 + 348u * member.record;
        auto who = m.half(p + 54);
        if (who >= Rules::peopleCount || m.half(p + 56) != member.record)
            return false;
        // A guest record can refer to the same appearance as the regular member.
        auto model = out.appearances[who == 10 ? 2 : who];
        auto &a = out.party.emplace_back(Carrier{member, who, model, {}});
        a.strength = m.half(p + 70);
        a.agility = m.half(p + 72);
        a.resilience = m.half(p + 74);
        a.wisdom = m.half(p + 76);
        a.luck = m.half(p + 78);
        a.status = m.word(p + 80);
        a.levelLimit = m.word(p + 324);
        bool empty = false;
        for (unsigned j = 0; j < a.equipped.size(); ++j) {
            auto id = member.items[j], gear = m.half(p + 288 + 2 * j);
            if (id >= ItemTable::limit(m) || gear > 5 || (!id && gear) || (id && empty))
                return false;
            empty = !id;
            a.equipped[j] = Gear(gear);
        }
    }
    std::array<bool, ItemTable::extended> seen{};
    bool empty = false;
    for (unsigned j = 0; j < 260; ++j) {
        auto id = m.half(0x79ae06 + 2 * j), qty = m.half(0x79ae06 + 520 + 2 * j);
        if (!id && !qty) {
            empty = true;
            continue;
        }
        if (!id || id >= ItemTable::limit(m) || seen[id] || !qty || qty > 999 || empty)
            return false;
        seen[id] = true;
        out.bag.push_back({id, qty});
    }
    out.museum = readExhibition(m, out);
    return true;
}
} // namespace bianca::detail
