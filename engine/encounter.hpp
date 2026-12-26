#pragma once
#include "session.hpp"
#include "damage.hpp"

namespace bianca {
// A slot is encounter-local. Record numbers survive changes in formation.
// Enemy slot 0 in View::enemies corresponds to combatant 4 here.
struct Combatant {
    uint8_t index{};
    std::optional<uint16_t> record;
    std::optional<uint8_t> group;
    bool ally() const { return index < 4; }
    bool operator==(const Combatant &) const = default;
};

enum class OrderKind {
    unknown,
    attack,
    skill,
    guard,
    item,
    flee,
    gesture,
    specialAttack,
    closeWagon,
    rush,
    imitate,
    merge,
    detonate
};

// One entry in a monster's decision list. The IDs for skills and items
// here refer to the local rules catalog. Gestures use battle messages.
// A policy can fail its preconditions or be replaced before execution.
struct EnemyPlan {
    OrderKind kind{};
    std::optional<unsigned> id;
    std::optional<unsigned> message;
    bool matches(OrderKind action, std::optional<uint16_t> actual) const {
        return kind != OrderKind::unknown && kind == action && (!id || id == actual);
    }
};

constexpr EnemyPlan enemyPlan(unsigned policy) {
    using K = OrderKind;
    auto skill = [](unsigned id) { return EnemyPlan{K::skill, id, {}}; };
    auto special = [](K kind) { return EnemyPlan{kind, {}, {}}; };
    if (policy >= 57 && policy <= 71)
        return skill(policy - 45);
    if (policy >= 72 && policy <= 74)
        return skill(policy - 42);
    if (policy >= 75 && policy <= 77)
        return skill(policy - 40);
    if (policy >= 78 && policy <= 89) {
        constexpr unsigned support[]{48, 41, 38, 39, 46, 33, 34, 45, 45, 44, 57, 56};
        return skill(support[policy - 78]);
    }
    if (policy >= 90 && policy <= 95)
        return skill(1 + (policy - 90) / 2);
    if (policy >= 96 && policy <= 97)
        return skill(policy - 92);
    if (policy >= 98 && policy <= 100)
        return skill(policy - 89);
    if (policy >= 102 && policy <= 106)
        return {K::gesture, {}, 210 + policy - 102};
    if (policy >= 115 && policy <= 132)
        return special(K::attack);
    if (policy >= 139 && policy <= 144)
        return skill(policy - 78);
    if (policy >= 146 && policy <= 151)
        return skill(policy - 79);
    if (policy >= 161 && policy <= 166)
        return skill(policy - 86);
    if (policy >= 171 && policy <= 185)
        return skill(policy - 71);
    if (policy >= 187 && policy <= 191)
        return {K::gesture, {}, 128 + policy - 187};
    if (policy >= 193 && policy <= 197)
        return skill(policy - 103);
    if (policy >= 213 && policy <= 218) {
        constexpr unsigned items[]{162, 33, 35, 184, 190, 166};
        return {K::item, items[policy - 213], {}};
    }
    switch (policy) {
    case 101:
        return skill(55);
    case 107:
        return skill(59);
    case 108:
        return skill(58);
    case 110:
        return special(K::specialAttack);
    case 111:
        return special(K::merge);
    case 112:
        return skill(60);
    case 113:
    case 114:
        return special(K::guard);
    case 134:
        return skill(87);
    case 137:
        return special(K::attack);
    case 138:
        return skill(85);
    case 145:
        return skill(86);
    case 152:
    case 153:
        return special(K::flee);
    case 154:
        return skill(88);
    case 158:
    case 159:
        return skill(policy - 85);
    case 160:
        return special(K::rush);
    case 167:
        return special(K::closeWagon);
    case 168:
        return special(K::imitate);
    case 169:
        return special(K::detonate);
    case 170:
        return skill(81);
    default:
        return {};
    }
}
struct Order {
    Combatant source;
    OrderKind kind{};
    std::optional<uint16_t> id; // native skill or inventory item
    std::optional<uint16_t> itemSlot;
    // A confirmed attack can name a group. The game chooses a victim later.
    std::optional<uint8_t> group;
    std::optional<Combatant> ally;
    int16_t selector = -1;
};
enum class BattleStep { other, strategy, command, enemyGroup, item, skill, ally, locked, playback };
struct Effect {
    // Consumed entries can lose their destination before the next action.
    std::optional<Combatant> source, target;
    int32_t action{}, value{}, result{};
};
struct Action {
    Combatant source;
    OrderKind kind{};
    int32_t code{}; // native execution code, including item markers
    std::optional<uint16_t> id;
    uint32_t count{};
    // The original queue can hold multiple effects per combatant.
    std::array<Effect, 288> queue;
    // Present only for an observed enemy decision compatible with
    // this execution. An empty value never authorizes a guess from HP.
    std::optional<uint16_t> policy;
    std::span<const Effect> effects() const { return {queue.data(), count}; }
};
struct Opponent {
    Combatant fighter;
    unsigned initial{}, current{}, hp{}, mp{};
    bool copied{};
    unsigned dropSource() const { return copied ? initial : current; }
};
// Decisions from the reward phase, before acceptance or distribution.
// A defeated fighter need no longer have an active slot.
struct Settlement {
    unsigned experience{}, gold{};
    std::optional<unsigned> drop, recruit;             // item and character IDs
    std::optional<unsigned> lootSource, recruitSource; // monster definitions
    bool scriptedJoin{};
};
// A battle requested by a scene. Some fights replace the current phase
// identifier during play. The originating record remains stable.
struct EventBattle {
    unsigned id{}, round{};
    std::optional<unsigned> phaseId;
};
struct Encounter {
    Stamp stamp;
    BattleStep step{};
    uint32_t state{}, phase{};
    std::optional<Combatant> choosing;
    std::optional<uint8_t> highlightedGroup;
    std::optional<Combatant> highlightedAlly;
    std::array<std::optional<Order>, 4> confirmed;
    std::optional<Action> playing;
    std::optional<uint16_t> commandWindow;

    std::optional<unsigned> region;
    std::optional<EventBattle> event;
    std::optional<Settlement> settlement;
    std::array<std::optional<Opponent>, 18> opponents{};
    std::array<std::optional<BattleDefense>, 22> defenses{};
    HitRules hits{};
    const BattleDefense *defense(unsigned index) const {
        return index < defenses.size() && defenses[index] ? &*defenses[index] : nullptr;
    }
    const Opponent *opponent(unsigned index) const {
        if (index < 4 || index >= 4 + opponents.size())
            return nullptr;
        const auto &slot = opponents[index - 4];
        return slot ? &*slot : nullptr;
    }
    const Panel *command(const View &v) const {
        const auto *p = v.focus();
        if (v.stamp != stamp || !p || commandWindow != p->window || p->rows[p->cursor].text.empty())
            return nullptr;
        return p;
    }
};

// Feed once per latch. Never reconstruct a choice from a playback result.
// The engine reuses the same field for a group and a resolved opponent.
class Round {
    Stamp last{};
    std::array<std::optional<Order>, 4> orders{};
    std::optional<Combatant> picker;
    std::optional<uint8_t> group;

  public:
    void observe(const Encounter &e) {
        if (e.stamp == last)
            return;
        const bool continuous = e.stamp.generation == last.generation && e.stamp.tick == last.tick + 1;
        if (!continuous)
            orders = {};
        if (e.step != BattleStep::playback) {
            for (unsigned i = 0; i < orders.size(); ++i) {
                auto &old = orders[i];
                auto next = e.confirmed[i];
                // Skills and items reuse the same selector for unrelated target
                // modes. Retain a group only on the observed confirmation edge.
                if (next && continuous && !next->ally &&
                    (next->kind == OrderKind::skill || next->kind == OrderKind::item)) {
                    if (picker == next->source && group && next->selector == *group + 1)
                        next->group = group;
                    else if (old && next->source == old->source && next->kind == old->kind &&
                             next->id == old->id && next->selector == old->selector)
                        next->group = old->group;
                }
                old = next;
            }
        }
        last = e.stamp;
        picker = e.choosing;
        group = e.highlightedGroup;
    }
    const Order *choice(Stamp current, Combatant who) const {
        if (current != last || !current.generation || !who.ally())
            return nullptr;
        const auto &o = orders[who.index];
        return o && o->source == who ? &*o : nullptr;
    }
};
} // namespace bianca
