#pragma once
#include "encounter.hpp"
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace bianca {
inline constexpr unsigned monsterDefinitions = 244;
struct Monster {
    unsigned id{};
    std::string name;
    unsigned agility{}, attack{}, defense{}, hp{}, mp{}, experience{}, gold{};
    unsigned drop{}, dropClass{}, recruitClass{}, recruitCharacter{};
    // The six native action slots can repeat and include AI-only commands.
    // They are not indices into the player's spell list.
    std::array<uint16_t, 6> actions{};

    Resistances resistances{};

    // Normal item roll, before the player's optional rate adjustment.
    // A copy uses the original definition and its own first threshold.
    std::optional<unsigned> dropDenominator(bool copy = false) const {
        if (!drop || dropClass > 7)
            return {};
        if (dropClass == 0)
            return copy ? 8 : 1;
        return dropClass == 7 ? 4096 : 4u << dropClass;
    }
};

// The opening formation and the surviving combatants answer different
// questions. A zero quantity is a parameter, never a live enemy.
struct BattleSetup {
    struct Group {
        unsigned monster{}, count{};
    };
    unsigned id{}, groupCount{};
    std::array<Group, 10> slots{};
    std::optional<unsigned> arena, parameter;
    unsigned cues{};
    std::span<const Group> groups() const {
        return std::span(slots).first(std::min<size_t>(slots.size(), groupCount));
    }
    unsigned count(unsigned monster) const {
        unsigned total = 0;
        for (auto group : groups())
            if (group.monster == monster)
                total += group.count;
        return total;
    }
};

class EventBattles {
    std::vector<BattleSetup> records;
    using Block = std::span<const uint8_t>;
    static unsigned half(Block data, size_t p) { return unsigned(data[p]) | (unsigned(data[p + 1]) << 8); }

  public:
    static constexpr std::string_view tag = "Battle Event Dat";
    static constexpr unsigned bytes = 676;
    // Return a validated offset in the member, never a guest pointer.
    static std::optional<unsigned> offset(Block data, unsigned id) {
        if (data.size() < 20 || !std::equal(tag.begin(), tag.end(), data.begin()))
            return {};
        unsigned n = half(data, 16);
        if (!n || id >= n || 16 + 2 * (1 + n) > data.size())
            return {};
        unsigned word = half(data, 18 + 2 * id), p = 16 + 2 * word;
        if (word <= n || p + 8 > data.size())
            return {};
        return p;
    }
    bool load(Block data) {
        records.clear();
        if (data.size() > bytes || !offset(data, 0))
            return false;
        std::vector<BattleSetup> pending;
        unsigned n = half(data, 16);
        unsigned p = 18 + 2 * n;
        for (unsigned i = 0; i < n; ++i) {
            if (offset(data, i) != p)
                return false;
            unsigned words = half(data, p), tail = half(data, p + 2);
            auto &row = pending.emplace_back();
            row.id = i;
            if (i >= 2)
                row.arena = half(data, p + 4);
            if (!words || words % 2 || words > 2 * row.slots.size() || tail > 48 ||
                p + 8 + 2 * (words + tail) > data.size())
                return false;
            p += 8;
            unsigned total = 0;
            for (unsigned j = 0; j < words; j += 2, p += 4) {
                auto monster = half(data, p), count = half(data, p + 2);
                if (!count) {
                    if (row.parameter)
                        return false;
                    row.parameter = monster;
                } else {
                    if (monster >= monsterDefinitions || (total += count) > 18)
                        return false;
                    row.slots[row.groupCount++] = {monster, count};
                }
            }
            if (!total)
                return false;
            unsigned end = p + 2 * tail;
            while (p < end) {
                if (end - p < 4 || ++row.cues > 16)
                    return false;
                auto type = half(data, p + 2);
                if (type > 5)
                    return false;
                p += type == 1 ? 6 : 4;
            }
            if (p != end)
                return false;
        }
        if (p != data.size())
            return false;
        records.swap(pending);
        return true;
    }
    auto entries() const { return std::span<const BattleSetup>(records); }
    const BattleSetup *find(unsigned id) const { return id < records.size() ? &records[id] : nullptr; }
};

struct RegionPool {
    struct Entry {
        unsigned weight, monster, quantity;
    };
    unsigned id{}, level{};
    bool permitsRecruitment{};
    std::array<Entry, 10> choices{};
    unsigned specialWeight{}, specialIndex{};
    bool nightOnly{};
};

// Storage includes companions left with the keeper. A party count alone
// cannot determine a monster's repeat rate or the remaining capacity.
struct Recruitment {
    Stamp stamp{};
    unsigned level{}, stored{};
    bool wagon{}, metKeeper{}, boughtWagon{};
    std::array<uint8_t, 87> owned{};
};
enum class JoinGate {
    unavailable,
    area,
    wagon,
    capacity,
    level,
    keeper,
    purchase,
    species,
    limit,
    rate,
    roll,
    guaranteed
};
struct JoinCheck {
    JoinGate gate = JoinGate::unavailable;
    unsigned character{}, owned{}, denominator{};
};

class Bestiary {
    std::vector<Monster> monsters;
    std::vector<RegionPool> pools;
    std::array<uint16_t, 24> joins{};
    using Block = std::span<const uint8_t>;
    static unsigned half(Block b, unsigned offset) { return b[offset] | unsigned(b[offset + 1]) << 8; }
    static unsigned word(Block b, unsigned offset) { return half(b, offset) | (half(b, offset + 2) << 16); }
    bool decode(Block people, Block areas, Block rates) {
        if (people.size() < peopleBytes || areas.size() < areaBytes || word(people, 0) != 0x41525043 ||
            word(people, 16) != monsterStart || word(areas, 0) != 0x52504e45 || word(areas, 4) != 32 ||
            word(areas, 8) != areaBytes)
            return false;
        if (!rates.empty()) {
            if (rates.size() != joins.size() * 2)
                return false;
            for (unsigned i = 0; i < joins.size(); ++i)
                joins[i] = uint16_t(half(rates, i * 2));
        }
        for (unsigned i = 0; i < monsterCount; ++i) {
            auto p = monsterStart + 72 * i;
            auto get = [&](unsigned j) { return half(people, p + j); };
            if (get(0) != i || get(38) >= 260 || get(40) > 7 || get(68) > 7 || get(70) >= 87)
                return false;
            auto *name = reinterpret_cast<const char *>(people.data() + p + 2);
            Monster row{i,       {name, std::find(name, name + 22, '\0')},
                        get(24), get(26),
                        get(28), get(30),
                        get(32), get(34),
                        get(36), get(38),
                        get(40), get(68),
                        get(70)};
            for (unsigned j = 0; j < row.actions.size(); ++j)
                row.actions[j] = uint16_t(get(42 + 2 * j));
            row.resistances.words = {unsigned(get(60)) | (unsigned(get(62)) << 16),
                                     unsigned(get(64)) | (unsigned(get(66)) << 16)};
            monsters.push_back(std::move(row));
        }
        for (unsigned i = 0; i < areaCount; ++i) {
            auto p = 32 + 82 * i;
            auto get = [&](unsigned j) { return half(areas, p + j); };
            if (get(0) != i || get(8) > 1 || get(80) > 1)
                return false;
            auto &area = pools.emplace_back();
            area.id = i;
            area.level = get(2);
            area.permitsRecruitment = get(8) == 1;
            for (unsigned j = 0; j < area.choices.size(); ++j) {
                auto &choice = area.choices[j];
                choice = {get(16 + 6 * j), get(18 + 6 * j), get(20 + 6 * j)};
                if (choice.monster >= monsterCount)
                    return false;
            }
            area.specialWeight = get(76);
            area.specialIndex = get(78);
            area.nightOnly = get(80) == 1;
        }
        return true;
    }

  public:
    EventBattles events;
    static constexpr unsigned monsterStart = 19952, monsterCount = monsterDefinitions, areaCount = 85;
    static constexpr unsigned peopleBytes = monsterStart + monsterCount * 72, areaBytes = 32 + areaCount * 82;
    bool load(Block people, Block areas, Block rates = {}) {
        *this = {};
        if (decode(people, areas, rates))
            return true;
        *this = {};
        return false;
    }
    const Monster *monster(unsigned id) const { return id < monsters.size() ? &monsters[id] : nullptr; }
    const RegionPool *region(unsigned id) const { return id < pools.size() ? &pools[id] : nullptr; }
    // This is one roll after story, party, storage and level checks.
    // A missing table or a scripted recruit has no ordinary denominator.
    std::optional<unsigned> recruitDenominator(unsigned id, unsigned owned) const {
        auto *m = monster(id);
        if (!m || !m->recruitCharacter || owned >= 3)
            return {};
        auto n = joins[owned * 8 + m->recruitClass];
        if (!n)
            return {};
        return n;
    }
    // Assess a candidate. The caller still needs the battle's actual
    // selection, suppression state and outcome to report an offer.
    JoinCheck check(const Recruitment &r, unsigned id, unsigned regionId, bool scripted = false) const {
        auto *enemy = monster(id);
        auto *pool = region(regionId);
        if (!r.stamp.generation || !enemy || (!scripted && !pool))
            return {};
        unsigned who = enemy->recruitCharacter;
        unsigned copies = r.owned[who];
        auto stop = [&](JoinGate gate) { return JoinCheck{gate, who, copies, 0}; };
        if (!scripted && !pool->permitsRecruitment)
            return stop(JoinGate::area);
        if (!r.wagon)
            return stop(JoinGate::wagon);
        if (r.stored >= 200)
            return stop(JoinGate::capacity);
        if (!scripted) {
            if (pool->level > r.level + 7)
                return stop(JoinGate::level);
            if (!r.metKeeper)
                return stop(JoinGate::keeper);
            if (!r.boughtWagon)
                return stop(JoinGate::purchase);
        }
        if (!who)
            return stop(JoinGate::species);
        if (copies >= 3)
            return stop(JoinGate::limit);
        auto rate = recruitDenominator(id, copies);
        if (!rate)
            return stop(JoinGate::rate);
        return {scripted ? JoinGate::guaranteed : JoinGate::roll, who, copies, scripted ? 1u : *rate};
    }
};
} // namespace bianca
