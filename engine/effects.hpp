#pragma once
#include "rules.hpp"

namespace bianca {
// A native resolver returns a magnitude or a yes/no result. This is
// separate from target selection and the later queued application.
struct EffectRoll {
    Impact effect;
    int amount{};
    unsigned consumed{};
};

namespace detail {
struct Magnitude {
    const BattleDefense &target;
    const BattleVitals &v;
    BattleRolls dice;
    bool spread;

    std::optional<EffectRoll> result(Impact effect, int n) const {
        if (dice.incomplete)
            return {};
        return EffectRoll{effect, n, dice.consumed};
    }
    int range(int lo, int hi) { return hi < lo ? lo : lo + int(dice.draw(unsigned(hi - lo + 1))); }
    float vary(float base) {
        if (!spread)
            return base;
        return fieldAdd(rateProduct(.8f, base), dice.fraction(rateProduct(.4f, base)));
    }
    float percent(Use use, unsigned skill = 0) {
        if (target.immune())
            return 0;
        if (use.channel() == Affinity::none)
            return dice.draw(2) ? 100.f : 0.f;
        auto value = target.check(use.channel(), use.empowered(), skill);
        if (!value) {
            dice.incomplete = true;
            return 0;
        }
        return value->percent;
    }
    bool passes(Use use, unsigned skill = 0) {
        auto roll = dice.draw(1000);
        return ResistanceCheck{percent(use, skill)}.passes(roll);
    }
    static bool valid(const BattleDefense &t) {
        if (!t.vitals || !t.physical || !validGuard(t.physical->guard) || (!t.enemy && !t.character))
            return false;
        auto &v = *t.vitals;
        auto bounded = [](int n) { return n >= -65535 && n <= 65535; };
        return bounded(v.hp) && bounded(v.mp) && bounded(v.maxHP) && bounded(v.maxMP) &&
               bounded(v.baseDefense) && bounded(v.defenseLimit) && bounded(v.defenseModifier);
    }
    // Flat reductions stack after percentage resistance. Some gear is
    // vulnerable to spells without being vulnerable to elemental breath.
    int reduction(unsigned id) const {
        if (target.enemy)
            return 0;
        auto armor = target.armor, shield = target.shield;
        bool fire = id >= 12 && id <= 17;
        bool ice = id >= 21 && id <= 23;
        bool wind = id >= 24 && id <= 26;
        bool hot = (id >= 64 && id <= 66) || id == 86;
        bool cold = id >= 67 && id <= 69;
        int delta = 0;
        if (fire || wind)
            delta += 10 * std::min(12u, target.heatRings);
        if (ice || (id >= 18 && id <= 20))
            delta += 10 * std::min(12u, target.coldRings);
        if (!(fire || ice || wind || hot || cold))
            return delta;
        if ((fire || ice || wind) && shield == 117)
            delta -= 20;
        if ((fire || hot) && shield == 123)
            delta += 7;
        if ((fire || hot) && shield == 130)
            delta += 15;
        if ((ice || cold) && shield == 127)
            delta += 15;
        if (hot || cold) {
            if (shield == 122)
                delta += 4;
            if (shield == 129 || shield == 124 || shield == 125)
                delta += 10;
            if (shield == 131)
                delta += 15;
            if (shield == 132)
                delta += 20;
        }
        if (armor == 114)
            delta += 30;
        if (armor == 115)
            delta += 35;
        if (fire || ice || wind) {
            if (armor == 105)
                delta += 10;
            if (armor == 101)
                delta += 15;
            if (armor == 104)
                delta += 20;
        }
        if (fire && armor == 93)
            delta += 15;
        if ((hot || fire) && armor == 103)
            delta += 25;
        if ((cold || hot || (fire && id >= 15)) && armor == 113)
            delta += 20;
        if ((hot || cold) && armor == 112)
            delta += 40;
        if (hot && armor == 100)
            delta += 10;
        if ((ice || cold) && armor == 108)
            delta += 15;
        if ((ice || cold) && armor == 109)
            delta += 25;
        return delta;
    }
    int skillDamage(const Skill &s) {
        float guard = target.physical->guard;
        if (s.id == 81) {
            float value = rateProduct(rateProduct(.8f, float(v.hp)), percent(s.use, s.id) / 100.f);
            if (value <= 1)
                return 0;
            return int(fieldAdd(fieldAdd(value, -1), .5f) * guard);
        }
        auto r = target.enemy ? s.party : s.monsters;
        float n = r.low ? range(r.low, r.high) : s.parameters[0];
        n = rateProduct(n * guard, percent(s.use, s.id) / 100.f);
        return std::max(0, int(fieldAdd(n, .5f)) - reduction(s.id));
    }
    int defenseChange(const Skill &s, bool increase) {
        if (v.hp <= 0 || (!increase && !passes(s.use, s.id)))
            return 0;
        float n = float(v.baseDefense);
        if (s.id == 44)
            n = rateProduct(n, .2f);
        else if (s.id == 45)
            n = rateProduct(n, .4f);
        else if (s.id == 34)
            n *= .5f;
        else if (s.id != 33)
            n = increase ? float(s.parameters[3]) : vary(s.parameters[3]);
        int limit = v.defenseLimit;
        int change = int(fieldAdd(n, .5f)) * (increase ? 1 : -1);
        int total = v.defenseModifier + change;
        // The queue stores a positive magnitude even for a debuff.
        if (total > limit)
            change = limit - v.defenseModifier;
        else if (total < -limit)
            change = limit + v.defenseModifier;
        return std::abs(change);
    }
    int skill(const Skill &s) {
        switch (s.use.family()) {
        case Impact::recoverHP: {
            if (v.hp <= 0)
                return 0;
            auto r = target.enemy ? s.monsters : s.party;
            return std::min(v.maxHP - v.hp, r.low ? range(r.low, r.high) : s.parameters[0]);
        }
        case Impact::damageHP:
            return v.hp <= 0 ? 0 : skillDamage(s);
        case Impact::raiseDefense:
            return defenseChange(s, true);
        case Impact::lowerDefense:
            return defenseChange(s, false);
        case Impact::damageMP:
        case Impact::drainMP:
            if (v.mp <= 0 || !passes(s.use, s.id))
                return 0;
            return s.party.low ? range(s.party.low, s.party.high) : s.parameters[1];
        case Impact::removePoison:
        case Impact::liftCurse:
            return v.hp > 0;
        case Impact::revive:
            return v.hp <= 0 && (s.id != 9 || dice.draw(10) >= 5);
        case Impact::reflectMagic:
        case Impact::absorbMagic:
        case Impact::dragonForm:
            return 1;
        case Impact::curse:
            return dice.draw(100) >= 63;
        default:
            return passes(s.use, s.id);
        }
    }
    int itemDamage(const Article &item) {
        float n;
        switch (item.id) {
        case 19:
            n = range(25, 55);
            break;
        case 33:
            n = range(30, 42);
            break;
        case 34:
        case 160:
            n = range(8, 24);
            break;
        case 63:
            n = range(35, 45);
            break;
        case 184:
            n = range(52, 68);
            break;
        case 164:
            n = range(10, 15);
            break;
        default:
            n = vary(float(item.parameter));
            break;
        }
        n = rateProduct(n * target.physical->guard, percent(item.use) / 100.f);
        if (item.id == 164 && target.immune())
            return 1;
        return int(fieldAdd(n, .5f));
    }
    std::optional<int> increase(Impact effect) {
        auto capped = [&](unsigned stat, unsigned max, int lo) {
            int amount = range(lo, lo + 2);
            return std::min(amount, int(max - std::min(max, stat)));
        };
        if (!v.permanent || !target.character || target.enemy)
            return {};
        const auto &p = *v.permanent;
        switch (effect) {
        case Impact::increaseStrength:
            return capped(p.strength, 255, 1);
        case Impact::increaseResilience:
            return capped(p.resilience, 255, 1);
        case Impact::increaseAgility:
            return capped(p.agility, 255, 1);
        case Impact::increaseWisdom:
            return capped(p.wisdom, 255, 1);
        case Impact::increaseMaxHP:
            return capped(v.maxHP, 999, 4);
        case Impact::increaseMaxMP:
            switch (*target.character) {
            case 9:
            case 16:
            case 17:
            case 22:
            case 24:
            case 26:
            case 28:
            case 38:
            case 44:
            case 52:
            case 53:
            case 55:
                return 0;
            default:
                return capped(v.maxMP, 999, 3);
            }
        default:
            return {};
        }
    }
    std::optional<int> article(const Article &item) {
        auto type = item.use.family();
        if (target.physical->untargetable)
            return 0;
        switch (type) {
        case Impact::recoverHP: {
            if (v.hp <= 0)
                return 0;
            int amount = item.parameter;
            if (item.id == 162)
                amount = range(30, 40);
            if (item.id == 173)
                amount = range(50, 60);
            if (item.id == 30 || item.id == 128)
                amount = range(75, 95);
            return std::min(amount, v.maxHP - v.hp);
        }
        case Impact::recoverMP: {
            if (v.hp <= 0)
                return 0;
            int amount = item.id == 169 ? range(20, 30) : item.id == 170 ? range(10, 15) : item.parameter;
            return int(fieldAdd(float(std::min(amount, v.maxMP - v.mp)), .5f));
        }
        case Impact::damageHP:
            return v.hp > 0 ? itemDamage(item) : 0;
        case Impact::removePoison:
            return int(v.hp > 0);
        case Impact::removeParalysis:
            return int(v.hp > 0 && v.paralyzed);
        case Impact::revive:
            return v.hp > 0 ? 0 : item.id == 39 ? int(dice.draw(2)) : 1;
        case Impact::banish:
        case Impact::sealMagic:
            return int(passes(item.use));
        case Impact::raiseDefense: {
            if (v.hp <= 0 || target.enemy)
                return 0;
            auto gain = rateProduct(.4f, float(v.baseDefense));
            if (fieldAdd(gain, float(v.defenseModifier)) > v.baseDefense)
                gain = float(v.baseDefense - v.defenseModifier);
            return std::max(0, int(gain));
        }
        default:
            break;
        }
        if (v.hp <= 0 && (item.use.target & 51) == 17)
            return 0;
        switch (type) {
        case Impact::increaseStrength:
        case Impact::increaseResilience:
        case Impact::increaseAgility:
        case Impact::increaseWisdom:
        case Impact::increaseMaxHP:
        case Impact::increaseMaxMP:
            return increase(type);
        case Impact::dragonForm:
        case Impact::removeConfusion:
        case Impact::absorbMagic:
        case Impact::reflectMagic:
            return 1;
        case Impact::attackBoost:
            return int(!target.physical->charged);
        default:
            return int(passes(item.use));
        }
    }
};
} // namespace detail

inline std::optional<EffectRoll> resolve(const HitRules &battle, const Article &item,
                                         const BattleDefense &target, std::span<const uint32_t> words) {
    if (!item.id || item.id >= Rules::itemCount || !item.use.effect || item.parameter > 32767 ||
        !detail::Magnitude::valid(target))
        return {};
    detail::Magnitude eval{target, *target.vitals, {words}, battle.spread};
    auto n = eval.article(item);
    if (!n)
        return {};
    return eval.result(item.use.family(), *n);
}
inline std::optional<EffectRoll> resolve(const HitRules &battle, const Skill &s, const BattleDefense &target,
                                         std::span<const uint32_t> words,
                                         const BattleDefense *source = nullptr) {
    if (!s.id || s.id >= Rules::skillCount || !detail::Magnitude::valid(target))
        return {};
    detail::Magnitude eval{target, *target.vitals, {words}, battle.spread};
    auto type = s.use.family();
    if (target.physical->untargetable || (battle.blockPaidMagic && s.mp > 0))
        return eval.result(type, 0);
    if (s.id == 85 && target.vitals->hp > 0) {
        if (!source)
            return {};
        auto hit = battle.roll(*source, target, PhysicalHit{s.id}, words);
        if (!hit)
            return {};
        return EffectRoll{type, hit->amount, hit->consumed};
    }
    auto n = eval.skill(s);
    return eval.result(type, n);
}
} // namespace bianca
