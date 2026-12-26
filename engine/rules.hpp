#pragma once
#include "encounter.hpp"
#include <algorithm>
#include <bit>
#include <string>
#include <vector>

namespace bianca {
// A definition is an input to the simulation. A queued result, a change in
// vitals and a message on screen are three separate observations.
enum class Impact {
    unknown,
    none,
    sealMagic,
    absorbMagic,
    reflectMagic,
    summon,
    recoverHP,
    damageHP,
    increaseMaxHP,
    recoverMP,
    damageMP,
    drainMP,
    increaseMaxMP,
    increaseStrength,
    raiseDefense,
    lowerDefense,
    increaseResilience,
    increaseAgility,
    increaseWisdom,
    removePoison,
    removeParalysis,
    revive,
    dispel,
    liftCurse,
    removeConfusion,
    sleep,
    instantDeath,
    blind,
    attackBoost,
    poison,
    severePoison,
    paralyze,
    lick,
    dance,
    intimidate,
    mist,
    random,
    banish,
    confuse,
    breathBarrier,
    metalForm,
    dragonForm,
    copyForm,
    rewind,
    charge,
    focus,
    meditate,
    lowerResistance,
    lure,
    reveal,
    cursedEquipment,
    curse,
    critical,
    dodge,
    combine,
    sacrifice,
    ringBreak,
    blownAway,
    spellBlocked,
    reviveAttempt,
    noEffect,
    stoneBreak,
    nothingHappened,
    ceiling,
    equipmentBlocked,
    orbBreak,
    poisonDamage,
    miss,
    randomOutcome,
    revert
};
constexpr std::string_view impactName(Impact effect) {
    constexpr std::string_view names[]{"unknown",
                                       "none",
                                       "sealMagic",
                                       "absorbMagic",
                                       "reflectMagic",
                                       "summon",
                                       "recoverHP",
                                       "damageHP",
                                       "increaseMaxHP",
                                       "recoverMP",
                                       "damageMP",
                                       "drainMP",
                                       "increaseMaxMP",
                                       "increaseStrength",
                                       "raiseDefense",
                                       "lowerDefense",
                                       "increaseResilience",
                                       "increaseAgility",
                                       "increaseWisdom",
                                       "removePoison",
                                       "removeParalysis",
                                       "revive",
                                       "dispel",
                                       "liftCurse",
                                       "removeConfusion",
                                       "sleep",
                                       "instantDeath",
                                       "blind",
                                       "attackBoost",
                                       "poison",
                                       "severePoison",
                                       "paralyze",
                                       "lick",
                                       "dance",
                                       "intimidate",
                                       "mist",
                                       "random",
                                       "banish",
                                       "confuse",
                                       "breathBarrier",
                                       "metalForm",
                                       "dragonForm",
                                       "copyForm",
                                       "rewind",
                                       "charge",
                                       "focus",
                                       "meditate",
                                       "lowerResistance",
                                       "lure",
                                       "reveal",
                                       "cursedEquipment",
                                       "curse",
                                       "critical",
                                       "dodge",
                                       "combine",
                                       "sacrifice",
                                       "ringBreak",
                                       "blownAway",
                                       "spellBlocked",
                                       "reviveAttempt",
                                       "noEffect",
                                       "stoneBreak",
                                       "nothingHappened",
                                       "ceiling",
                                       "equipmentBlocked",
                                       "orbBreak",
                                       "poisonDamage",
                                       "miss",
                                       "randomOutcome",
                                       "revert"};
    static_assert(std::size(names) == unsigned(Impact::revert) + 1);
    return unsigned(effect) < std::size(names) ? names[unsigned(effect)] : names[0];
}
constexpr Impact impact(int code) {
    switch (code) {
    case 0:
        return Impact::none;
    case 4:
        return Impact::sealMagic;
    case 6:
        return Impact::absorbMagic;
    case 7:
        return Impact::reflectMagic;
    case 8:
        return Impact::summon;
    case 17:
        return Impact::recoverHP;
    case 18:
        return Impact::damageHP;
    case 25:
        return Impact::increaseMaxHP;
    case 33:
        return Impact::recoverMP;
    case 34:
        return Impact::damageMP;
    case 37:
        return Impact::drainMP;
    case 41:
        return Impact::increaseMaxMP;
    case 57:
        return Impact::increaseStrength;
    case 65:
        return Impact::raiseDefense;
    case 66:
        return Impact::lowerDefense;
    case 73:
        return Impact::increaseResilience;
    case 89:
        return Impact::increaseAgility;
    case 105:
        return Impact::increaseWisdom;
    case 129:
        return Impact::removePoison;
    case 145:
        return Impact::removeParalysis;
    case 161:
        return Impact::revive;
    case 176:
        return Impact::dispel;
    case 193:
        return Impact::liftCurse;
    case 209:
        return Impact::removeConfusion;
    case 256:
        return Impact::sleep;
    case 512:
        return Impact::instantDeath;
    case 768:
        return Impact::blind;
    case 1024:
        return Impact::attackBoost;
    case 1280:
        return Impact::poison;
    case 1536:
        return Impact::severePoison;
    case 1792:
        return Impact::paralyze;
    case 2048:
        return Impact::lick;
    case 2304:
        return Impact::dance;
    case 2560:
        return Impact::intimidate;
    case 2816:
        return Impact::mist;
    case 3072:
        return Impact::random;
    case 4608:
        return Impact::banish;
    case 4864:
        return Impact::confuse;
    case 5120:
        return Impact::breathBarrier;
    case 5376:
        return Impact::metalForm;
    case 5632:
        return Impact::dragonForm;
    case 5888:
        return Impact::copyForm;
    case 6144:
        return Impact::rewind;
    case 6400:
        return Impact::charge;
    case 6656:
        return Impact::focus;
    case 6912:
        return Impact::meditate;
    case 7168:
        return Impact::lowerResistance;
    case 7424:
        return Impact::lure;
    // Results emitted by the battle resolver independently of definitions.
    case 7872:
        return Impact::critical;
    case 7875:
        return Impact::dodge;
    case 7878:
        return Impact::combine;
    case 7879:
        return Impact::revive;
    case 7880:
        return Impact::sacrifice;
    case 7881:
        return Impact::severePoison;
    case 7882:
        return Impact::ringBreak;
    case 7886:
        return Impact::blownAway;
    case 7887:
        return Impact::spellBlocked;
    case 7888:
    case 7906:
        return Impact::recoverHP;
    case 7889:
        return Impact::reviveAttempt;
    case 7890:
        return Impact::noEffect;
    case 7891:
        return Impact::stoneBreak;
    case 7892:
        return Impact::nothingHappened;
    case 7893:
        return Impact::ceiling;
    case 7894:
    case 7895:
        return Impact::equipmentBlocked;
    case 7897:
        return Impact::orbBreak;
    case 7905:
        return Impact::poisonDamage;
    case 7909:
        return Impact::miss;
    case 7914:
        return Impact::drainMP;
    case 8161:
        return Impact::revert;
    case 8160:
        return Impact::reveal;
    case 8192:
        return Impact::cursedEquipment;
    case 11520:
    case 11776:
    case 12032:
    case 12288:
    case 12544:
        return Impact::curse;
    default:
        return code >= 8128 && code <= 8159 ? Impact::randomOutcome : Impact::unknown;
    }
}

constexpr Impact impact(const Effect &entry) {
    return impact(entry.result);
}

// Random magic has multiple phases. A cue may announce an outcome or
// conclude one without changing a stat on this tick.
enum class RandomCue {
    loseMP,
    restoreMP,
    escape,
    shatter,
    giantAttack,
    giantLeaves,
    caveIn,
    stopTime,
    surge,
    freeze,
    dragonForm,
    metalTransform,
    metalForm,
    flood,
    dispel,
    haste,
    reserveName,
    reserveEnters,
    reserveReturns,
    charge,
    floodCall,
    light,
    mist,
    terror,
    echo,
    giantArrives,
    distantSound,
    breakSound,
    meteors,
    caveEcho,
    horseRuns,
    horseKicks
};
constexpr std::optional<RandomCue> randomCue(int result) {
    if (result < 8128 || result > 8159)
        return {};
    return RandomCue(result - 8128);
}

enum class Aim { unknown, automatic, ally, allies, party, enemy, group, enemies, special };
struct Use {
    uint16_t effect, target;
    Impact family() const { return impact(effect); }
    // Target selector format. Automatic effects need not affect just the user.
    Aim aim() const {
        switch (target & 255) {
        case 0x10:
            return Aim::automatic;
        case 0x11:
            return Aim::ally;
        case 0x12:
            return Aim::allies;
        case 0x13:
            return Aim::party;
        case 0x21:
            return Aim::enemy;
        case 0x22:
            return Aim::group;
        case 0x23:
            return Aim::enemies;
        case 0x32:
        case 0x33:
            return Aim::special;
        default:
            return Aim::unknown;
        }
    }
    unsigned affinity() const { return target >> 8; }
    Affinity channel() const { return Affinity(affinity() & 31); }
    bool empowered() const { return target & 0x2000; }
};
struct Skill {
    uint16_t id;
    std::string name;
    Use use;
    std::optional<ResistanceCheck> check(const BattleDefense &defense) const {
        return defense.check(use.channel(), use.empowered(), id);
    }
    uint16_t availability, mp;
    std::array<int16_t, 7> parameters;
    // Offense indexes the recipient's side, healing indexes the acting side.
    struct Range {
        int16_t low{}, high{};
    };
    Range party{}, monsters{};
    bool field() const { return availability & 1; }
    bool battle() const { return availability & 2; }
};
enum class Gear { none, weapon, armor, shield, head, accessory };
// Three packed, signed values can address five distinct stat channels.
struct GearBonuses {
    std::array<int16_t, 5> values{};
    static GearBonuses unpack(unsigned mask, std::array<int16_t, 3> packed) {
        GearBonuses result;
        unsigned j = 0;
        for (unsigned i = 0; i < result.values.size() && j < packed.size(); ++i)
            if (mask & (1u << i))
                result.values[i] = packed[j++];
        return result;
    }
    int attack() const { return values[0]; }
    int defense() const { return values[1]; }
    int agility() const { return values[2]; }
};
struct Article {
    uint16_t id;
    std::string name, alternate;
    Use use;
    uint16_t parameter;
    bool consumable;
    uint32_t buy, sell, equipmentMask;
    Gear slot;
    uint16_t attribute;
    int16_t bonus;
    uint16_t ward{};
    GearBonuses bonuses{};
    std::optional<ResistanceCheck> check(const BattleDefense &defense) const {
        return defense.check(use.channel(), use.empowered());
    }
};
struct Lesson {
    uint16_t level, skill;
};
struct CharacterTemplate {
    uint16_t id;
    std::string name;
    uint16_t startingLevel, limit;
    uint32_t experience;
    uint16_t hp, mp, strength, agility, resilience, wisdom, luck, equipmentGroup;
    std::array<uint16_t, 12> loadout;
    std::vector<Lesson> progression;
    bool equipmentMaskIncludes(const Article &item) const {
        return item.slot != Gear::none && equipmentGroup < 24 &&
               (item.equipmentMask & (1u << equipmentGroup));
    }
};

class Rules {
    using Block = std::span<const uint8_t>;
    std::vector<uint8_t> people, actions, inventory;
    static constexpr unsigned header = 32, personSize = 160, itemSize = 160, skillSize = 124;
    static uint16_t half(Block b, unsigned p) { return uint16_t(b[p] | unsigned(b[p + 1]) << 8); }
    static uint32_t word(Block b, unsigned p) { return half(b, p) | (uint32_t(half(b, p + 2)) << 16); }
    static int16_t number(Block b, unsigned p) { return std::bit_cast<int16_t>(half(b, p)); }
    static std::string label(Block b, unsigned p, unsigned n) {
        const char *s = reinterpret_cast<const char *>(b.data() + p);
        return {s, std::find(s, s + n, '\0')};
    }

  public:
    static constexpr unsigned peopleCount = 87, itemCount = 260, skillCount = 120;
    static constexpr unsigned peopleBytes = header + peopleCount * personSize;
    static constexpr unsigned skillStart = header + itemCount * itemSize;
    static constexpr unsigned actionBytes = skillStart + skillCount * skillSize;
    unsigned availableItems() const { return inventory.empty() ? itemCount : unsigned(inventory.size()/itemSize); }
    bool load(Block cpra, Block impr, Block liveItems = {}) {
        *this = {};
        if (cpra.size() < peopleBytes || impr.size() < actionBytes || word(cpra, 0) != 0x41525043 ||
            word(impr, 0) != 0x52504d49 || word(cpra, 4) != header || word(impr, 4) != header ||
            word(cpra, 8) != peopleBytes || word(impr, 8) != skillStart)
            return false;
        for (unsigned i = 0; i < peopleCount; ++i) {
            unsigned p = header + personSize * i;
            if (half(cpra, p) != i || half(cpra, p + 38) >= 24)
                return false;
            for (unsigned j = 40; j < 64; j += 2)
                if (half(cpra, p + j) >= itemCount)
                    return false;
            for (unsigned j = 66; j < 128; j += 4)
                if (half(cpra, p + j) >= skillCount)
                    return false;
        }
        for (unsigned i = 1; i < itemCount; ++i)
            if (half(impr, header + i * itemSize + 68) > 5)
                return false;
        if (!liveItems.empty()) {
            if (liveItems.size() != (itemCount + 4) * itemSize)
                return false;
            for (unsigned i=1; i<liveItems.size()/itemSize; ++i)
                if (half(liveItems, i * itemSize + 68) > 5)
                    return false;
            inventory.assign(liveItems.begin(), liveItems.end());
        }
        people.assign(cpra.begin(), cpra.begin() + peopleBytes);
        actions.assign(impr.begin(), impr.begin() + actionBytes);
        return true;
    }
    // Values own their local labels. Template names are not player-assigned names.
    std::optional<CharacterTemplate> character(unsigned id) const {
        if (id >= peopleCount || people.empty())
            return {};
        unsigned p = header + id * personSize;
        if (!half(people, p + 2))
            return {};
        CharacterTemplate result{uint16_t(id),
                                 label(people, p + 4, 12),
                                 half(people, p + 16),
                                 half(people, p + 18),
                                 word(people, p + 20),
                                 half(people, p + 24),
                                 half(people, p + 26),
                                 half(people, p + 28),
                                 half(people, p + 30),
                                 half(people, p + 32),
                                 half(people, p + 34),
                                 half(people, p + 36),
                                 half(people, p + 38),
                                 {},
                                 {}};
        for (unsigned i = 0; i < result.loadout.size(); ++i)
            result.loadout[i] = half(people, p + 40 + 2 * i);
        for (unsigned i = 64; i < 128; i += 4) {
            auto level = half(people, p + i), skill = half(people, p + i + 2);
            if (skill)
                result.progression.push_back({level, skill});
        }
        return result;
    }
    std::optional<Skill> skill(unsigned id) const {
        if (!id || id >= skillCount || actions.empty())
            return {};
        unsigned p = skillStart + id * skillSize;
        Skill result{
            uint16_t(id),          label(actions, p, 20), {half(actions, p + 38), half(actions, p + 48)},
            half(actions, p + 22), half(actions, p + 46), {}};
        result.party = {number(actions, p + 116), number(actions, p + 118)};
        result.monsters = {number(actions, p + 120), number(actions, p + 122)};
        for (unsigned i = 0; i < result.parameters.size(); ++i)
            result.parameters[i] = number(actions, p + 24 + 2 * i);
        return result;
    }
    std::optional<Article> item(unsigned id) const {
        if (!id || id >= availableItems() || actions.empty())
            return {};
        auto items = inventory.empty() ? Block(actions).subspan(header) : Block(inventory);
        unsigned p = itemSize * id;
        auto flags = half(items, p + 48);
        return Article{
            uint16_t(id),
            label(items, p, 24),
            label(items, p + 24, 24),
            {uint16_t(flags & 0x3fff), half(items, p + 84)},
            half(items, p + 50),
            bool(flags & 0x4000),
            word(items, p + 56),
            word(items, p + 60),
            word(items, p + 64),
            Gear(half(items, p + 68)),
            half(items, p + 70),
            number(items, p + 72),
            half(items, p + 82),
            GearBonuses::unpack(half(items, p + 70),
                                {number(items, p + 72), number(items, p + 74), number(items, p + 76)})};
    }
    std::optional<Use> definition(OrderKind kind, unsigned id) const {
        if (kind == OrderKind::skill) {
            if (auto x = skill(id))
                return x->use;
        } else if (kind == OrderKind::item) {
            if (auto x = item(id))
                return x->use;
        }
        return {};
    }
    std::optional<Use> definition(const Order &o) const {
        if (o.id)
            return definition(o.kind, *o.id);
        return {};
    }
    std::optional<Use> definition(EnemyPlan plan) const {
        return plan.id ? definition(plan.kind, *plan.id) : std::nullopt;
    }
    std::optional<Use> definition(const Action &a) const {
        if (a.id)
            return definition(a.kind, *a.id);
        return {};
    }
};
} // namespace bianca
