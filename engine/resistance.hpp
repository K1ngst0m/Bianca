#pragma once
#include "field_math.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cmath>
#include <optional>

namespace bianca {
// These are shared resistance channels. A breath and a spell may use the
// same channel while producing completely different effects.
enum class Affinity : uint8_t {
    none,
    flame,
    blaze,
    blast,
    frost,
    wind,
    lightning,
    blindness,
    sleep,
    deathOrParalysis,
    expulsion,
    mpDrain,
    seal,
    confusion,
    defenseLoss,
    sacrifice,
    channel16,
    poison,
    lostTurn
};

struct Resistances {
    std::array<uint32_t, 2> words{};

    std::optional<unsigned> grade(Affinity channel) const {
        auto i = unsigned(channel) - 1;
        if (i >= unsigned(Affinity::lostTurn))
            return {};
        return (words[i / 15] >> (28 - 2 * (i % 15))) & 3;
    }
    void equip(uint16_t ward) {
        unsigned level = (ward >> 6) & 3;
        if (!level)
            return;
        auto raise = [&](Affinity channel, uint16_t mask) {
            if ((ward & mask) && level > grade(channel).value_or(3)) {
                unsigned shift = 30 - 2 * unsigned(channel);
                words[0] = (words[0] & ~(3u << shift)) | (level << shift);
            }
        };
        using A = Affinity;
        raise(A::flame, 256);
        raise(A::blaze, 256);
        raise(A::blast, 2048);
        raise(A::frost, 512);
        raise(A::wind, 1024);
        raise(A::deathOrParalysis, 4096);
        for (auto a : {A::sleep, A::seal, A::confusion})
            raise(a, 32768);
    }
};

namespace detail {
// The battle formulas use a truncated single-precision
// product. Rounding up here can flip the last accepted roll.
inline float rateProduct(float a, float b) {
    const double exact = double(a) * b;
    float v = float(exact);
    // The low Booth correction in the second mantissa also affects exact products.
    bool below = v == exact && v != 0 && (std::bit_cast<uint32_t>(b) & 2);
    return std::abs(v) > std::abs(exact) || below ? std::nextafter(v, 0.f) : v;
}
} // namespace detail
struct ResistanceCheck {
    float percent{};
    // Use the supplied random word for the skill check. Never advance the
    // session RNG. The two comparisons have different strict boundaries.
    bool passes(uint32_t random) const {
        const int roll = int((random & 0xffffff) % 1000);
        const int limit = int(detail::rateProduct(percent > 0 ? std::min(percent, 100.f) : 0.f, 10.f));
        return (roll & 16) ? roll > 1000 - limit : roll < limit;
    }
};

struct PhysicalStats {
    int attack{}, defense{}, agility{};
    // Several timed states can coexist. Only these affect strike estimates.
    bool charged{}, untargetable{};
    float guard = 1;
    bool focused{}, impaired{}, weaponSuppressed{}, forceCritical{};
};

struct Strike {
    unsigned skill{};
    float scale = 1;
    bool ignoreMetal{}, checkTarget = true;
};

struct BattleVitals {
    int hp{}, mp{}, maxHP{}, maxMP{};
    int baseDefense{}, defenseModifier{}, defenseLimit{};
    bool paralyzed{};
    struct Attributes {
        unsigned strength, resilience, agility, wisdom, luck;
    };
    std::optional<Attributes> permanent;
};
struct BattleDefense {
    Resistances innate, equipped;
    std::optional<unsigned> enemy, character;
    bool weakened{}, breathBarrier{};
    uint16_t armor{}, shield{}, head{};
    unsigned wardRings{};
    unsigned coldRings{}, heatRings{};
    uint16_t weapon{};
    std::optional<PhysicalStats> physical;
    std::optional<BattleVitals> vitals;

    // The evaluator can return negative values. This is a planning score,
    // before the game rolls for misses, critical hits and damage spread.
    std::optional<int> estimate(const BattleDefense &target, Strike move = {}) const {
        if (!physical || !target.physical || !std::isfinite(move.scale) || move.scale < 0 ||
            move.scale > 256 || move.skill >= 120)
            return {};
        const auto &src = *physical, &dst = *target.physical;
        if (src.attack < -65535 || src.attack > 65535 || dst.defense < 0 || dst.defense > 65535 ||
            !(dst.guard == 1 || dst.guard == .5f || dst.guard == .25f))
            return {};
        if (move.checkTarget && dst.untargetable)
            return 0;
        if (move.skill == 116)
            return int(5.f * src.attack * dst.guard);
        float damage = (float(src.attack * (move.skill == 85 ? 5 : 1)) - .5f * dst.defense) * .5f;
        if (!enemy && (weapon == 19 || weapon == 26 || weapon == 46)) {
            auto rate = target.check(weapon == 46 ? Affinity::blaze : Affinity::frost, false);
            if (!rate)
                return {};
            damage = detail::rateProduct(damage, rate->percent / 100.f);
        }
        damage = detail::fieldAdd(damage * dst.guard, .5f);
        if (src.charged)
            damage = detail::rateProduct(damage, 1.8f);
        int score = int(detail::rateProduct(damage, move.scale));
        if ((!move.ignoreMetal && target.enemy && !target.character && target.immune()) ||
            (move.skill == 85 && target.equipped.grade(Affinity::deathOrParalysis) == 3))
            score &= 1;
        return score;
    }

    // A copied fighter can have both identifiers. The copy borrows the
    // character's grades but keeps the enemy's immunity and rate curve.
    bool immune() const {
        if (enemy)
            return *enemy == 45 || *enemy == 75 || *enemy == 162;
        return character == 31;
    }

    std::optional<ResistanceCheck> check(Affinity a, bool strong, unsigned skill = 0) const {
        auto level = equipped.grade(a);
        if (!level || (!enemy && !character))
            return {};
        if (immune() || *level == 3)
            return ResistanceCheck{};
        float weight = *level == 0   ? 100.f
                       : *level == 1 ? (strong || weakened ? 100.f : 80.f)
                                     : (strong || weakened ? 66.f : 33.f);
        if (enemy)
            return ResistanceCheck{weight};
        float result = partyRate(a, strong, skill, *level, weight);
        if (breathBarrier && ((skill >= 64 && skill <= 69) || skill == 86))
            result = detail::rateProduct(result, 0.7f);
        if (armor == 109 && (skill == 30 || skill == 31))
            result *= 0.5f;
        if (head == 153 && skill == 32)
            result = 0;
        using A = Affinity;
        if (a == A::sleep || a == A::deathOrParalysis || a == A::seal || a == A::confusion) {
            if (head == 150)
                result *= 0.5f;
            for (unsigned i = 0; i < std::min(wardRings, 12u); ++i)
                result *= 0.25f;
        }
        if (shield == 133 &&
            (skill == 30 || skill == 31 || skill == 35 || skill == 36 || skill == 41 || skill == 48))
            result *= 0.5f;
        return ResistanceCheck{result};
    }

  private:
    float partyRate(Affinity a, bool strong, unsigned skill, unsigned grade, float weight) const {
        using A = Affinity;
        float scale = weight / 100.f;
        if (*character == 3) {
            switch (a) {
            case A::flame:
            case A::blaze:
            case A::blast:
            case A::lightning:
                return detail::rateProduct((weakened ? 100.f : 80.f), scale);
            case A::frost:
            case A::wind:
                return detail::rateProduct((weakened ? 50.f : 33.f), scale);
            case A::blindness:
                return detail::rateProduct((weakened ? 37.5f : 20.6f), scale);
            case A::sleep:
                if (strong)
                    return detail::rateProduct((weakened ? 50.f : 24.7f), scale);
                [[fallthrough]];
            case A::seal:
                return detail::rateProduct((weakened ? 37.5f : 12.3f), scale);
            case A::defenseLoss:
                return detail::rateProduct(
                    (skill == 33 ? (weakened ? 100.f : 80.f) : (weakened ? 62.5f : 60.f)), scale);
            default:
                return 0;
            }
        }
        if (a == A::expulsion)
            return 0;
        if (a == A::channel16)
            return detail::rateProduct((weakened ? 37.5f : 12.5f), scale);
        if (*character >= 16) {
            if (a == A::defenseLoss)
                return detail::rateProduct((grade == 0   ? 100.f
                                            : grade == 1 ? (weakened ? 100.f : 80.f)
                                                         : (weakened ? 50.f : 33.f)),
                                           scale);
            if (a <= A::lightning || a == A::mpDrain)
                return detail::rateProduct(100.f, scale);
            if (skill == 36)
                return grade < 2 ? 100.f : (weakened ? 87.5f : 66.f);
            if (weakened)
                return grade == 0 ? 62.5f : grade == 1 ? 50.f : 37.5f;
            return grade == 0 ? 50.f : grade == 1 ? 35.f : 15.f;
        }
        float chance = 100;
        switch (a) {
        case A::blindness:
            chance = weakened ? 87.5f : 62.5f;
            break;
        case A::sleep:
            chance = (strong ? 75.f : 37.5f) + (weakened ? 25.f : 0.f);
            break;
        case A::deathOrParalysis:
            chance = (skill == 72 || skill == 84 ? 12.5f : 37.5f) + (weakened ? 25.f : 0.f);
            break;
        case A::seal:
        case A::poison:
        case A::lostTurn:
            chance = weakened ? 62.5f : 37.5f;
            break;
        case A::confusion:
            chance = weakened ? 50.f : 25.f;
            break;
        case A::defenseLoss:
            if (skill != 33)
                chance = weakened ? 87.5f : 70.f;
            break;
        default:
            break;
        }
        return detail::rateProduct(chance, scale);
    }
};
} // namespace bianca
