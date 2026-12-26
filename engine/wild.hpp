#pragma once
#include "program.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>

namespace bianca {
// Scripted fights bypass this entire path. The field controller checks
// these gates only at a step, never at a fixed interval of video frames.
struct EncounterSwitch {
    bool enabled;
    static std::optional<EncounterSwitch> read(const Instruction &i) {
        if (i.opcode == 90 || i.opcode == 91)
            return EncounterSwitch{i.opcode == 90};
        return {};
    }
};
struct WildZone {
    unsigned pool{}, terrain{}, backdrop{};
    std::optional<unsigned> cell{};
};
struct WalkRoll {
    unsigned steps{}, grace{}, range{};
    float limit{};
    bool varianceDraw{};
    unsigned draws() const { return unsigned(varianceDraw) + unsigned(range != 0); }
    bool check(unsigned first, unsigned second) const { return accepts(varianceDraw ? second : first); }
    bool accepts(unsigned randomWord) const {
        return steps >= grace && (!range || float((randomWord & 0xffffffu) % range) <= limit);
    }
};
struct WalkCheck {
    enum class Result { unavailable, disabled, noZone, pending, repel, noRate, expired, grace, roll };
    Result result = Result::unavailable;
    std::optional<WalkRoll> test{};
};
struct WildState {
    bool enabled{}, scriptEnabled{}, pending{}, extra{};
    unsigned level{}, phase{}, steps{}, repel{}, slow{}, fast{};
    std::optional<unsigned> lastPool{}, overridePool{};
    bool allowed() const { return enabled && scriptEnabled; }
};
struct WildAtlas {
    struct Room {
        std::string key;
        unsigned pool{}, backdrop{};
    };
    struct Terrain {
        std::array<char, 3> tag;
        unsigned rate{}, backdrop{};
    };
    struct Density {
        unsigned level{};
        float factor{};
    };
    Stamp stamp{};
    WildState state;
    bool roomPath{};
    std::optional<WildZone> current{};
    std::array<std::vector<Room>, 3> rooms;
    std::array<std::array<uint8_t, 256>, 5> maps{};
    std::array<Terrain, 21> ground{};
    std::array<std::array<float, 10>, 2> rates{};
    std::array<Density, 85> pools{};

    std::optional<WildZone> room(Era era, std::string_view key, std::optional<unsigned> force = {}) const {
        if (unsigned(era) >= rooms.size() || key.empty())
            return {};
        for (const auto &r : rooms[unsigned(era)]) {
            if (r.key != key || r.pool == 99)
                continue;
            unsigned pool = force.value_or(r.pool);
            if (pool >= pools.size())
                return {};
            return WildZone{pool, 9, r.backdrop};
        }
        return {};
    }
    std::optional<WildZone> world(Era era, unsigned layer, std::string_view tile,
                                  std::optional<unsigned> force = {}) const {
        if (tile.size() < 7 || unsigned(era) > 2 || layer > 3)
            return {};
        for (auto &g : ground) {
            if (tile.substr(1, 3) != std::string_view(g.tag.data(), 3))
                continue;
            if (g.rate == 3)
                return {};
            std::optional<unsigned> cell;
            unsigned pool;
            auto pair = tile.substr(4, 2);
            if (pair == "er" || pair == "ER") {
                if (tile[6] < '0' || tile[6] > '2')
                    return {};
                constexpr unsigned special[2][3] = {{83, 84, 83}, {81, 82, 82}};
                pool = special[era == Era::adulthood][tile[6] - '0'];
            } else {
                unsigned x = (tile[4] & 31) - 1u, y = ((tile[5] & 15) - 1u) * 2;
                if (x >= 16 || y >= 15)
                    return {};
                cell = x + 16 * (y + (tile[6] == 'd'));
                unsigned bank = layer == 0 ? unsigned(era) : layer == 2 ? 4 : 3;
                pool = maps[bank][*cell];
            }
            if (force)
                pool = *force;
            if (pool >= pools.size())
                return {};
            unsigned backdrop = layer == 1                  ? 15
                                : layer != 2                ? g.backdrop
                                : tile[0] == 'z'            ? 17
                                : tile.substr(1, 2) == "po" ? 18
                                                            : 16;
            return WildZone{pool, g.rate, backdrop, cell};
        }
        return {};
    }
    WalkCheck next(unsigned variance) const { return next(current, variance); }
    // Supply the low bits of a separate variance draw. Range zero means
    // an automatic zero remainder. This is the unmodified game rule.
    WalkCheck next(std::optional<WildZone> zone, unsigned variance) const {
        using R = WalkCheck::Result;
        if (!state.allowed())
            return {R::disabled};
        if (state.pending)
            return {R::pending};
        if (!zone)
            return {R::noZone};
        if (zone->pool >= pools.size() || zone->terrain >= 10 || state.phase > 3)
            return {};
        auto &area = pools[zone->pool];
        if (state.repel == 1)
            return {R::expired};
        if (state.repel > 1 && state.level >= area.level + 5)
            return {R::repel};
        float limit = rates[state.phase == 1][zone->terrain] * area.factor;
        if (!std::isfinite(limit) || limit < 0 || limit > 1024)
            return {};
        if (!limit)
            return {R::noRate};
        if (state.fast == 1 || state.slow == 1)
            return {R::expired};
        if (state.fast)
            limit *= 2;
        if (state.slow)
            limit *= .75f;
        auto grace = unsigned(std::max(3, 10 - int(limit)));
        if (state.extra)
            limit *= 2;
        if (state.steps > 0x1000000)
            return {};
        // The room path starts a fresh count on a pool change.
        unsigned steps = (roomPath && state.lastPool != zone->pool ? 0 : state.steps) + !state.extra;
        bool varied = float(steps) < 180.f / limit;
        int range = varied ? 256 - (int(steps) - int(grace)) * int(1 + (variance & 3)) : int(2 * limit);
        WalkRoll roll{steps, grace, range < 0 ? 1u : unsigned(range), limit, varied};
        return {steps < grace ? R::grace : R::roll, roll};
    }
};
} // namespace bianca
