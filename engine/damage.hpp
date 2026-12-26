#pragma once
#include "resistance.hpp"
#include <span>

namespace bianca {
// One call to the physical resolver. The caller supplies the execution code
// (including the item or special marker) and the per-hit scale.
struct PhysicalHit {
    unsigned code{};
    float scale = 1;
    bool allowCritical{}, checkTarget = true;
};
struct DamageRoll {
    int amount{};
    unsigned consumed{};
    bool critical{}, spentFocus{}, missed{}, blocked{};
};
namespace detail {
// A replay provides an immutable tape. An incomplete draw invalidates
// the whole calculation even if the final amount happens to be zero.
struct BattleRolls {
    std::span<const uint32_t> words;
    unsigned consumed{};
    bool incomplete{};
    unsigned draw(unsigned modulus) {
        if (!modulus || consumed >= words.size()) {
            incomplete = true;
            return 0;
        }
        return (words[consumed++] & 0xffffffu) % modulus;
    }
    std::optional<DamageRoll> finish(DamageRoll value) const {
        if (incomplete)
            return {};
        value.consumed = consumed;
        return value;
    }
    float fraction(float width) {
        if (!width)
            return 0.f;
        return draw(unsigned(rateProduct(100000.f, width))) / 100000.f;
    }
    float vary(float base, float attack, float threshold) {
        if (base <= threshold)
            return float(draw(2));
        if (base <= attack / 16)
            return fraction(attack / 16);
        float delta = fieldAdd(fraction(base / 8), -base / 16);
        float jitter = fieldAdd(draw(200000) / 100000.f, -1.f);
        return fieldAdd(jitter, fieldAdd(base, delta));
    }
};
inline bool validGuard(float guard) {
    return guard == 1 || guard == .5f || guard == .25f;
}
} // namespace detail

struct HitRules {
    bool spread = true, forceCritical{}, nextCritical{}, blockPaidMagic{};
    // Random magic can summon a reserve member. Use their equipped
    // attack before temporary battle effects, even for a one-hit visit.
    std::optional<DamageRoll> reserve(int attack, const BattleDefense &target,
                                      std::span<const uint32_t> words) const {
        if (!target.physical || attack < 0 || attack > 65535)
            return {};
        auto &dst = *target.physical;
        if (dst.defense < 0 || dst.defense > 65535 || !detail::validGuard(dst.guard))
            return {};
        if (dst.untargetable)
            return DamageRoll{0, 0, false, false, false, true};
        detail::BattleRolls dice{words};
        float amount = (attack - dst.defense * .5f) * .5f;
        if (spread)
            amount = dice.vary(amount, float(attack), 0);
        return dice.finish({int(detail::fieldAdd(amount * dst.guard, .5f))});
    }
    std::optional<DamageRoll> roll(const BattleDefense &source, const BattleDefense &target, PhysicalHit hit,
                                   std::span<const uint32_t> words) const {
        if (!source.physical || !target.physical || !std::isfinite(hit.scale) || hit.scale < 0 ||
            hit.scale > 256 || hit.code > 8192)
            return {};
        const auto &src = *source.physical, &dst = *target.physical;
        if (src.attack < 0 || src.attack > 65535 || dst.defense < 0 || dst.defense > 65535 ||
            !detail::validGuard(dst.guard))
            return {};
        DamageRoll out;
        detail::BattleRolls dice{words};
        auto finish = [&](int value) -> std::optional<DamageRoll> {
            out.amount = value;
            return dice.finish(out);
        };
        using detail::fieldAdd;
        using detail::rateProduct;
        auto round = [](float value) { return detail::fieldAdd(value, .5f); };
        if (hit.checkTarget && dst.untargetable) {
            out.blocked = true;
            return finish(0);
        }
        float attack = float(src.attack);
        if (hit.code == 4140)
            return finish(int(round(rateProduct(attack, (95 + dice.draw(11)) / 100.f)) * dst.guard));
        if (hit.allowCritical && !source.enemy &&
            (dice.draw(64) == 4 || forceCritical || nextCritical || src.forceCritical)) {
            out.critical = true;
            float rate = rateProduct(.01f, 95.f + dice.draw(10));
            float critical = round(rateProduct(std::max(1.f, attack), rate));
            return finish(int(std::max(critical, 1.f) * dst.guard));
        }
        if (hit.code == 116)
            return finish(int(5 * attack * dst.guard));

        float half = dst.defense * .5f;
        float amount = (attack - half) * .5f;
        if (spread) {
            amount = dice.vary(amount, attack, .5f);
            if (hit.code == 85)
                amount = fieldAdd(attack, dice.fraction(rateProduct(.05f, attack)));
        }
        auto miss = [&]() {
            out.missed = src.impaired && dice.draw(8) < 5;
            return out.missed;
        };
        auto focus = [&](float value) {
            out.spentFocus = true;
            return rateProduct(value, fieldAdd(2.f, dice.draw(50000) / 100000.f));
        };
        bool metal = target.enemy && !target.character && target.immune();
        unsigned weapon = source.enemy || src.weaponSuppressed ? 0 : source.weapon;
        if (hit.code != 8192 && hit.code != 85 && (weapon == 19 || weapon == 26 || weapon == 46)) {
            // Elemental blades take a separate route, including a different
            // metal roll and a focus multiplier before truncation.
            auto rate = target.check(weapon == 46 ? Affinity::blaze : Affinity::frost, false);
            if (!rate)
                return {};
            if (amount < 0)
                amount = 1;
            amount = fieldAdd(amount, rateProduct(amount, rate->percent / 200.f));
            amount = fieldAdd(rateProduct(amount / 100.f, float(dice.draw(11))), rateProduct(.95f, amount));
            if (src.charged)
                amount = rateProduct(amount, 1.8f);
            amount = round(amount);
            if (metal)
                return finish(dice.draw(11) & 1);
            if (miss())
                amount = 0;
            return finish(int(src.focused ? focus(amount) : amount));
        }
        amount *= dst.guard;
        if (amount < 1)
            amount = float(dice.draw(2));
        amount = round(amount);
        if (spread) {
            if (hit.code != 85 && hit.code != 4193 && miss())
                amount = 0;
            if (src.charged)
                amount = rateProduct(amount, 1.8f);
        }
        int n = int(rateProduct(amount, hit.scale));
        if (metal)
            n &= 1;
        if (src.focused)
            return finish(int(focus(float(n))));
        if (hit.code == 85) {
            if (n > 0)
                n = int(rateProduct(attack, (100 + dice.draw(6)) / 100.f));
            if (target.equipped.grade(Affinity::deathOrParalysis) == 3)
                n &= 1;
            n = int(round(float(int(n * dst.guard))));
            if (n <= 0)
                n = int(dice.draw(2));
        } else if (!source.enemy && source.weapon == 17)
            n = int(float(n) * .75f);
        return finish(n);
    }
};
} // namespace bianca
