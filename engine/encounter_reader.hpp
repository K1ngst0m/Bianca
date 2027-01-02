#pragma once
#include "bestiary.hpp"
#include "item_table.hpp"
#include "rules.hpp"

namespace bianca::detail {
class EncounterReader {
    Memory m;
    static constexpr unsigned service = 0x9552d0;
    static constexpr unsigned fighters = 0x745fb0, party = 0x7483e8, turn = 0x79bd70;
    static constexpr unsigned entry(unsigned i) { return fighters + 300 * i; }
    std::optional<Combatant> fighter(unsigned i) const {
        if (i >= 22 || !m.bytes[entry(i)])
            return {};
        Combatant result{uint8_t(i), {}, {}};
        if (i < 4) {
            const auto d = m.word(entry(i) + 132) - 0x788030;
            if (d % 0x15c || d / 0x15c >= 256)
                return {};
            result.record = d / 0x15c;
        } else {
            const auto d = m.word(entry(i) + 144) - 0x748580;
            if (d % 480 || d / 480 >= 7)
                return {};
            result.group = d / 480;
        }
        return result;
    }
    std::optional<Combatant> member(unsigned i) const {
        if (i >= 4)
            return {};
        const unsigned d = m.word(party + 4 * i) - fighters;
        return d % 300 || d / 300 >= 4 ? std::nullopt : fighter(d / 300);
    }
    static OrderKind kind(unsigned code) {
        switch (code) {
        case 0:
            return OrderKind::attack;
        case 1:
            return OrderKind::skill;
        case 2:
            return OrderKind::guard;
        case 3:
            return OrderKind::item;
        case 5:
            return OrderKind::flee;
        default:
            return OrderKind::unknown;
        }
    }
    static OrderKind execution(unsigned code) {
        switch (code) {
        case 6:
            return OrderKind::gesture;
        case 9:
            return OrderKind::specialAttack;
        case 11:
            return OrderKind::closeWagon;
        case 12:
            return OrderKind::rush;
        case 13:
            return OrderKind::imitate;
        case 14:
            return OrderKind::merge;
        case 16:
            return OrderKind::detonate;
        default:
            return kind(code);
        }
    }
    void orders(Encounter &out, unsigned limit) const {
        for (unsigned i = 0; i < limit; ++i) {
            auto src = member(i);
            if (!src)
                continue;
            const unsigned p = entry(src->index);
            Order o{};
            o.source = *src;
            o.kind = kind(m.half(p + 206));
            if (o.kind == OrderKind::unknown)
                continue;
            o.selector = m.read<int16_t>(p + 210);
            if (o.kind == OrderKind::attack && o.selector >= 1 && o.selector <= 7)
                o.group = o.selector - 1;
            if (o.kind == OrderKind::skill || o.kind == OrderKind::item) {
                if (const auto id = m.half(p + 208); id != 0xffff)
                    o.id = id;
                if (m.half(p + 222) != 0xffff && o.selector >= 0 && o.selector < 4)
                    o.ally = fighter(o.selector);
                if (o.kind == OrderKind::item && m.half(p + 214) < 12)
                    o.itemSlot = m.half(p + 214);
            }
            out.confirmed[src->index] = o;
        }
    }
    std::optional<EventBattle> event() const {
        auto data = catalog();
        auto p = m.word(service + 4), id = m.word(service + 96);
        auto offset = EventBattles::offset(data, id);
        if (!offset || m.word(service + 20) != p - 16 + *offset)
            return {};
        EventBattle battle{id, m.word(service + 88), {}};
        auto phase = m.word(service + 92);
        if (phase < m.half(p))
            battle.phaseId = phase;
        return battle;
    }
    void enemies(Encounter &out) const {
        out.event = event();
        if (auto area = m.word(0x747680); area < Bestiary::areaCount)
            out.region = area;
        auto table = m.word(0x7047c4);
        if (table < 0x480000 || table > m.bytes.size() - 72 * Bestiary::monsterCount || (table & 3))
            return;
        auto definition = [&](unsigned p) -> std::optional<unsigned> {
            unsigned d = p - table;
            if (d % 72 || d / 72 >= Bestiary::monsterCount || m.half(p) != d / 72)
                return {};
            return d / 72;
        };
        // Both the pointers and the previous tally survive into other
        // encounters. Only inspect them during the first results state.
        if (out.state == 33) {
            constexpr unsigned result = 0x748340;
            auto item = m.read<int32_t>(result + 52), recruit = m.read<int32_t>(result + 56);
            if ((item == -1 || (item > 0 && item < 260)) &&
                (recruit == -1 || (recruit > 0 && recruit < 87))) {
                auto &s = out.settlement.emplace();
                s.experience = m.word(result + 36);
                s.gold = m.word(result + 40);
                if (item > 0)
                    s.drop = unsigned(item);
                if (recruit > 0)
                    s.recruit = unsigned(recruit);
                auto source = [&](unsigned pointer, bool copy) -> std::optional<unsigned> {
                    unsigned p = m.word(pointer);
                    if (p < entry(4) || p >= entry(22) || (p - fighters) % 300 || m.word(p + 156))
                        return {};
                    return definition(m.word(p + (copy && (m.word(p + 172) & 65536) ? 116 : 112)));
                };
                s.lootSource = source(0x79d9a4, true);
                s.recruitSource = source(0x79d9a0, false);
                s.scriptedJoin = m.bytes[0x747cc5] != 0;
            }
        }
        for (unsigned i = 4; i < 22; ++i) {
            auto slot = fighter(i);
            if (!slot)
                continue;
            unsigned p = entry(i);
            auto original = definition(m.word(p + 116)), current = definition(m.word(p + 112));
            // A full transformation can replace the group's definition
            // as well as the fighter's current form.
            const auto group = m.word(0x748580 + 480 * (*slot->group) + 124);
            if (!original || !current || (*original != group && *current != group))
                continue;
            out.opponents[i - 4] = Opponent{*slot,           *original,       *current,
                                            m.word(p + 156), m.word(p + 160), bool(m.word(p + 172) & 65536)};
        }
    }
    std::optional<BattleDefense> defense(const Encounter &out, unsigned index) const {
        auto p = entry(index);
        if (!m.bytes[p])
            return {};
        BattleDefense result{};
        auto &v = result.vitals.emplace();
        v.hp = m.read<int32_t>(p + 156);
        v.mp = m.read<int32_t>(p + 160);
        v.defenseModifier = m.read<int32_t>(p + 248);
        v.paralyzed = m.word(p + 172) & 4;
        result.weakened = m.bytes[p + 28] != 0;
        result.breathBarrier = m.word(p + 172) & 16384;
        const auto flags = m.word(p + 172);
        auto physical = [&](int attack, int defense, int agility, bool nullDefense = false) {
            auto add = [&](int a, unsigned offset) {
                return std::bit_cast<int32_t>(uint32_t(a) + m.word(p + offset));
            };
            attack = add(attack, 240);
            if (index < 4)
                attack = std::max(0, attack);
            defense = nullDefense ? 0 : std::max(0, add(defense, 248));
            float guard = 1;
            if (m.half(p + 206) == 2 && !(flags & 0x06000005))
                guard = index >= 4 && m.half(p + 230) == 114 ? .25f : .5f;
            if (index < 4 && result.armor == 90 && (flags & 5))
                guard = .5f;
            result.physical = PhysicalStats{attack,
                                            defense,
                                            add(agility, 244),
                                            bool(flags & 32768),
                                            bool(flags & 0x800000),
                                            guard,
                                            m.bytes[p + 5] != 0,
                                            bool(flags & 0x80002),
                                            bool(flags & 0x1000000),
                                            index < 4 && m.bytes[m.word(p + 132) + 85] != 0};
        };
        unsigned person = m.word(p + 132);
        if (index >= 4) {
            auto foe = out.opponent(index);
            if (!foe || person)
                return {};
            result.enemy = foe->current;
            auto monster = m.word(p + 112);
            v.maxHP = m.half(monster + 30);
            v.maxMP = m.half(monster + 32);
            v.baseDefense = m.read<int16_t>(monster + 28);
            v.defenseLimit = foe->copied ? m.read<int32_t>(p + 264) : v.baseDefense;
            if (!(m.word(p + 172) & 65536)) {
                auto def = m.word(p + 112);
                result.innate.words = {m.word(def + 60), m.word(def + 64)};
                result.equipped = result.innate;
                physical(m.read<int16_t>(def + 26), m.read<int16_t>(def + 28), m.read<int16_t>(def + 24));
                return result;
            }
            physical(m.read<int32_t>(p + 260), m.read<int32_t>(p + 264), m.read<int32_t>(p + 268));
            person = m.word(p + 136);
        } else if (m.word(p + 112))
            return {};
        unsigned d = person - 0x788030;
        if (d % 348 || d / 348 >= 256 || m.half(person + 56) != d / 348 ||
            m.half(person + 54) >= Rules::peopleCount)
            return {};
        result.character = m.half(person + 54);
        result.innate.words = {m.word(person + 92), m.word(person + 96)};
        result.equipped = result.innate;
        auto table = m.word(0x7047d4);
        auto limit = ItemTable::limit(m);
        if (limit == Rules::itemCount &&
            (table < 0x480000 || table > m.bytes.size() - 160 * Rules::itemCount || (table & 3) ||
             m.word(0x7047d8) != table + 160 * Rules::itemCount))
            return {};
        int attack = m.read<int16_t>(person + 70), defense = m.read<int16_t>(person + 74), speed = 0;
        bool fixed = false, unarmored = false, doubled = false;
        for (unsigned j = 0; j < 12; ++j) {
            if (!m.half(person + 288 + j * 2))
                continue;
            auto id = m.half(person + 264 + j * 2);
            if (!id || id >= limit)
                return {};
            auto item = table + 160 * id;
            switch (Gear(m.half(item + 68))) {
            case Gear::weapon:
                if (!result.weapon)
                    result.weapon = id;
                break;
            case Gear::armor:
                if (!result.armor)
                    result.armor = id;
                break;
            case Gear::shield:
                if (!result.shield)
                    result.shield = id;
                break;
            case Gear::head:
                if (!result.head)
                    result.head = id;
                break;
            case Gear::accessory:
                if (id == 158)
                    ++result.wardRings;
                if (id == 159)
                    ++result.coldRings;
                if (id == 160)
                    ++result.heatRings;
                break;
            default:
                return {};
            }
            auto ward = m.half(item + 82);
            result.equipped.equip(ward);
            fixed |= (ward & 31) == 14;
            doubled |= (ward & 31) == 23;
            unarmored |= (ward & 31) == 25;
            auto bonus = GearBonuses::unpack(
                m.half(item + 70),
                {m.read<int16_t>(item + 72), m.read<int16_t>(item + 74), m.read<int16_t>(item + 76)});
            attack += bonus.attack();
            defense += bonus.defense();
            speed += bonus.agility();
        }
        if (index < 4) {
            speed = (m.read<int16_t>(person + 72) + std::min(speed, 255)) * (doubled ? 2 : 1);
            v.maxHP = m.read<int32_t>(person + 332);
            v.maxMP = m.read<int32_t>(person + 340);
            v.permanent =
                BattleVitals::Attributes{m.half(person + 70), m.half(person + 74), m.half(person + 72),
                                         m.half(person + 76), m.half(person + 78)};
            v.baseDefense = v.defenseLimit = fixed ? 54 : unarmored ? 0 : defense;
            physical(fixed ? 69 : attack, v.baseDefense,
                     fixed                 ? 43
                     : result.armor == 113 ? 0
                                           : std::min(speed, 255),
                     unarmored);
        }
        return result;
    }
    bool playback(Encounter &out) const {
        // The queue survives between turns. Only read it during dispatch,
        // application or result display, never in the scheduler.
        if (out.phase < 4 || out.phase > 16)
            return true;
        constexpr auto q = turn + 268;
        const unsigned count = m.word(q + 12);
        const auto who = fighter(m.word(q));
        if (!who || count > 288)
            return false;
        auto &a = out.playing.emplace();
        a.source = *who;
        a.code = m.read<int32_t>(q + 4);
        const unsigned actor = entry(who->index);
        a.kind = execution(m.half(actor + 206));
        if (a.kind == OrderKind::skill && a.code >= 0 && a.code < 4096)
            a.id = uint16_t(a.code);
        if (a.kind == OrderKind::item && a.code >= 4096 && a.code < 8192)
            a.id = uint16_t(a.code - 4096);
        if (!who->ally() && !(m.word(actor + 172) & 65536)) {
            auto policy = m.half(actor + 230);
            auto plan = enemyPlan(policy);
            if (plan.matches(a.kind, a.id) && (!plan.message || plan.message == m.half(actor + 224)))
                a.policy = policy;
        }
        a.count = count;
        for (unsigned j = 0; j < count; ++j) {
            const auto p = q + 16 + j * 24;
            a.queue[j] = {fighter(m.word(p + 8)), fighter(m.word(p)), m.read<int32_t>(p + 12),
                          m.read<int32_t>(p + 4), m.read<int32_t>(p + 16)};
        }
        return true;
    }

  public:
    explicit EncounterReader(Memory mem) : m(mem) {}
    std::optional<uint16_t> partyRecord(unsigned slot) const {
        auto active = member(slot);
        return active ? active->record : std::nullopt;
    }
    Bytes catalog() const {
        unsigned p = m.word(service + 4);
        if (p < 0x480010 || p > m.bytes.size() - EventBattles::bytes + 16 || (p & 1) ||
            m.word(service) != p - 16 || m.word(service + 8) != p || m.word(service + 12) != p + 2)
            return {};
        return m.bytes.subspan(p - 16, EventBattles::bytes);
    }
    bool read(Encounter &out) const {
        out.state = m.word(turn);
        enemies(out);
        out.hits = {m.bytes[0x747cc0] != 0, m.bytes[0x747cc2] != 0, m.bytes[0x747cc4] != 0,
                    m.bytes[0x79da04] != 0};
        for (unsigned i = 0; i < out.defenses.size(); ++i)
            out.defenses[i] = defense(out, i);
        out.phase = m.word(turn + 232);
        const auto index = m.half(0x747ea0);
        auto window = [&](unsigned pointer) {
            const uint32_t offset = m.word(pointer) - 0x72e6b0;
            if (!(offset % 0xb44) && offset / 0xb44 < 32)
                out.commandWindow = uint16_t(offset / 0xb44);
        };
        switch (out.state) {
        case 10:
            out.step = BattleStep::strategy;
            window(0x747e0c);
            return true;
        case 11:
            out.step = BattleStep::command;
            window(0x747e08);
            break;
        case 12:
            out.step = BattleStep::enemyGroup;
            if (const auto g = m.word(0x7047ac); g < 7 && m.bytes[0x748580 + 480 * g])
                out.highlightedGroup = g;
            break;
        case 15:
            out.step = BattleStep::item;
            window(0x747e14);
            break;
        case 16:
            out.step = BattleStep::skill;
            window(0x747e14);
            break;
        case 17:
            out.step = BattleStep::ally;
            out.highlightedAlly = member(m.half(0x747ea4));
            break;
        case 27:
        case 28:
            out.step = BattleStep::locked;
            orders(out, 4);
            return true;
        case 29:
            out.step = BattleStep::playback;
            return playback(out);
        default:
            return true;
        }
        if (index >= 4)
            return false;
        out.choosing = member(index);
        orders(out, index);
        return out.choosing.has_value();
    }
};
} // namespace bianca::detail
