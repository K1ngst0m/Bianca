#pragma once
#include "field.hpp"
#include "story.hpp"
#include "exhibition.hpp"
#include "rules.hpp"

namespace bianca {
struct ItemEvent {
    enum class Kind {
        present,
        absent,
        carried,
        notCarried,
        award,
        remove,
        addToBag,
        presentIncludingReserve,
        grantAndEquip,
        grantToRecord,
        storeAll,
        storeLoose,
        discardAll
    };
    Kind kind;
    unsigned id;
    unsigned parameter{}; // member selector or award mode
    static std::optional<ItemEvent> read(const Instruction &i) {
        auto &v = i.operands;
        switch (i.opcode) {
        case 294:
            return ItemEvent{Kind::storeAll, 0, v[0]};
        case 295:
            return ItemEvent{Kind::grantAndEquip, v[1], v[0]};
        case 340:
            return ItemEvent{Kind::grantToRecord, v[1], v[0]};
        case 412:
            return ItemEvent{Kind::storeLoose, 0, v[0]};
        case 414:
            return ItemEvent{Kind::discardAll, 0, v[0]};
        case 192:
            return ItemEvent{Kind::present, v[0]};
        case 372:
            return ItemEvent{Kind::presentIncludingReserve, v[0]};
        case 193:
            return ItemEvent{Kind::absent, v[0]};
        case 194:
            return ItemEvent{Kind::carried, v[1], v[0]};
        case 195:
            return ItemEvent{Kind::notCarried, v[1], v[0]};
        case 196:
            return ItemEvent{Kind::award, v[0], v[1]};
        case 197:
            return ItemEvent{Kind::remove, v[0]};
        case 198:
            return ItemEvent{Kind::addToBag, v[0]};
        default:
            return {};
        }
    }
};

// A request, not confirmation that a full or locked formation changed.
// Distinguish references to scene residents, appearance IDs and save slots.
struct RosterEvent {
    enum class Kind {
        joinResident,
        guestResident,
        add,
        remove,
        queueRemoval,
        order,
        setGuest,
        removeGuest,
        createCub,
        nameCub,
        restoreOrder
    };
    Kind kind;
    std::optional<unsigned> object{}, model{}, rank{};
    bool deferred{};
    static std::optional<RosterEvent> read(const Instruction &i) {
        using K = Kind;
        auto &v = i.operands;
        auto model = v[0] & 4095;
        switch (i.opcode) {
        case 61:
            return RosterEvent{K::joinResident, v[0], {}, v[1]};
        case 62:
            return RosterEvent{K::guestResident, v[0]};
        case 94:
            return RosterEvent{K::add, {}, model};
        case 95:
            return RosterEvent{K::remove, {}, model};
        case 98:
            return RosterEvent{K::queueRemoval, {}, model, {}, true};
        case 230:
            return RosterEvent{K::order, {}, model, v[1], v[2] != 0};
        case 231:
            return RosterEvent{K::setGuest, {}, model, v[1], v[2] != 0};
        case 232:
            return RosterEvent{K::removeGuest, {}, model, {}, v[1] != 0};
        case 233:
            return RosterEvent{K::createCub, {}, 213};
        case 234:
            return RosterEvent{K::nameCub, {}, 213};
        case 259:
            return RosterEvent{K::restoreOrder};
        default:
            return {};
        }
    }
};

struct GoldEvent {
    enum class Kind { adjust, halve };
    Kind kind;
    int32_t delta{};
    static std::optional<GoldEvent> read(const Instruction &i) {
        if (i.opcode == 210)
            return GoldEvent{Kind::adjust, std::bit_cast<int32_t>(i.operands[0])};
        if (i.opcode == 211)
            return GoldEvent{Kind::halve};
        return {};
    }
    // The parity test uses the spendable balance. The actual debit uses
    // the wallet even when global flag 3 masks that balance.
    unsigned after(unsigned wallet, unsigned cap, bool masked) const {
        if (kind == Kind::halve)
            return std::min(cap, wallet / 2 + (!masked && (wallet & 1)));
        return unsigned(std::clamp<int64_t>(int64_t(wallet) + delta, 0, cap));
    }
};

struct Recovery {
    enum class Kind { one, active, all, rest, revive };
    enum class Resource { hp, mp, both };
    enum class Amount { full, half, quarter, one };
    Kind kind;
    unsigned selector{};
    Resource resource = Resource::both;
    Amount amount = Amount::full;
    bool livingOnly{}, charge{};
    struct Result {
        unsigned hp, mp;
    };
    static std::optional<Recovery> read(const Instruction &i) {
        auto &v = i.operands;
        switch (i.opcode) {
        case 214:
        case 219: {
            if (v[1] > 2 || v[2] > 7 || (i.opcode == 219 && v[0] > 1))
                return {};
            auto k = i.opcode == 214 ? Kind::one : (v[0] ? Kind::all : Kind::active);
            return Recovery{k, i.opcode == 214 ? v[0] : 0, Resource(v[1]), Amount(v[2] & 3), v[2] >= 4};
        }
        case 215:
            return Recovery{Kind::rest, 0, Resource::both, Amount::full, true};
        case 216:
            return Recovery{Kind::revive, v[0], Resource::both, Amount::full, false, v[1] != 0};
        default:
            return {};
        }
    }
    // Values are assigned from maxima, even when the result lowers HP.
    Result apply(const Member &m) const {
        auto target = [&](unsigned limit) {
            return amount == Amount::one ? std::min(limit, 1u) : limit >> (unsigned(amount) & 3);
        };
        if ((livingOnly && !m.hp) || (kind == Kind::revive && m.hp))
            return {m.hp, m.mp};
        return {resource == Resource::mp ? m.hp : target(m.maxHp),
                resource == Resource::hp ? m.mp : target(m.maxMp)};
    }
};

struct Award {
    enum class Kind { casinoCoins, heroStrength, levels, restoreRecord };
    Kind kind;
    unsigned amount{}, selector{};
    static std::optional<Award> read(const Instruction &i) {
        auto v = i.operands[0];
        switch (i.opcode) {
        case 322:
            return Award{Kind::casinoCoins, v & 255};
        case 323:
            return Award{Kind::heroStrength, v & 255};
        case 373:
            return Award{Kind::levels, i.operands[1] & 255, v};
        case 417:
            return Award{Kind::restoreRecord, 0, v};
        default:
            return {};
        }
    }
};
struct Carrier {
    Member stats;
    uint16_t character{}, appearance{};
    std::array<Gear, 12> equipped{};
    unsigned strength{}, agility{}, resilience{}, wisdom{}, luck{}, status{}, levelLimit{};
    unsigned count(unsigned id) const {
        return id ? unsigned(std::count(stats.items.begin(), stats.items.end(), id)) : 0;
    }
    std::optional<int> attack(const Rules &rules) const {
        if (strength > 32767)
            return {};
        int value = int(strength);
        bool fixed = false;
        for (unsigned i = 0; i < equipped.size(); ++i) {
            if (equipped[i] == Gear::none)
                continue;
            auto item = rules.item(stats.items[i]);
            if (!item || item->slot != equipped[i])
                return {};
            value += item->bonuses.attack();
            fixed |= (item->ward & 31) == 14;
        }
        return fixed ? 69 : value;
    }
    std::optional<unsigned> wearing(Gear slot) const {
        if (slot != Gear::none)
            for (unsigned j = 0; j < equipped.size(); ++j)
                if (equipped[j] == slot)
                    return stats.items[j];
        return {};
    }
};

struct FormationEvent {
    enum class Group { family, people };
    Group group{};
    bool sizeToGroup{}, solo{};
    unsigned minimum{};
    static std::optional<FormationEvent> read(const Instruction &i) {
        if (i.opcode != 258 && i.opcode != 347)
            return {};
        auto mode = i.operands[0] & 255;
        if (mode > 4)
            return {};
        return FormationEvent{mode < 3 ? Group::family : Group::people, mode != 0 && mode != 3, mode == 2,
                              i.opcode == 347 ? i.operands[1] : 0};
    }
};
struct Formation {
    std::array<unsigned, 8> records{};
    unsigned size{}, active{};
};

// Temporary script storage, independent of the menu's formation backup.
// These buffers survive their consumer. Presence does not imply a pending restore.
struct SceneMemory {
    std::optional<Formation> order;
    std::array<uint16_t, 12> equipment{};
    std::array<uint16_t, 3> companions{};
    unsigned count{}, phase{};
    bool reserveLocked{};
};

struct Supplies {
    Stamp stamp;
    std::optional<Exhibition> museum;
    std::vector<Carrier> party;
    std::vector<Item> bag;
    unsigned active{}, gold{}, casinoCoins{}, coinLimit{};
    bool reserveAccessible{}, heroInventoryFull{};
    // Field locks have a separate wagon override from item predicates.
    bool keysFromReserve{};
    std::array<uint16_t, 2> guestModels{};
    std::array<uint16_t, Rules::peopleCount> appearances{};

    // The script tests wagon ownership even in areas where its members
    // cannot be selected. The saved order is a single backup, not a stack.
    bool hasWagon{};
    std::optional<Formation> savedOrder{};
    SceneMemory scene;
    std::optional<Formation> arrange(const FormationEvent &event, Era era) const {
        Formation result;
        if (party.empty() || party.size() > result.records.size() || active > party.size() || active > 4 ||
            event.minimum > 4 || event.minimum > party.size())
            return {};
        std::array<bool, 8> placed{};
        auto take = [&](auto accept) {
            for (unsigned j = 0; j < party.size(); ++j) {
                const auto &p = party[j];
                if (!placed[j] && accept(p.character == 10 ? 2u : p.character, p.stats.hp)) {
                    result.records[result.size++] = p.stats.record;
                    placed[j] = true;
                }
            }
        };
        if (event.group == FormationEvent::Group::family) {
            for (auto group : {0u, 2u, 6u, 7u})
                take([&](unsigned id, unsigned) { return id == group || (group == 2 && id == 5); });
            take([](unsigned id, unsigned) { return id < 16; });
            if (era == Era::childhood)
                take([](unsigned id, unsigned) { return id == 16; });
        } else {
            take([](unsigned id, unsigned hp) { return id < 16 && hp; });
            take([](unsigned id, unsigned) { return id < 16; });
        }
        result.active = hasWagon && event.sizeToGroup ? std::min(4u, result.size) : active;
        result.active = event.solo ? 1u : std::max(result.active, event.minimum);
        take([](unsigned, unsigned) { return true; });
        return result;
    }

    // Some events check every human, even when the wagon cannot enter.
    bool anyLiving(bool monsters, bool includeReserve) const {
        for (unsigned j = 0; j < party.size() && (includeReserve || j < active); ++j)
            if ((party[j].character >= 16) == monsters && party[j].stats.hp)
                return true;
        return false;
    }
    bool accompanies(unsigned model, bool allowWagon, bool allowFallen) const {
        if (std::find(guestModels.begin(), guestModels.end(), model) != guestModels.end())
            return true;
        auto it = std::find(appearances.begin(), appearances.end(), baseAppearance(model & 4095));
        if (it == appearances.end())
            return false;
        const auto who = unsigned(it - appearances.begin());
        for (unsigned j = 0; j < party.size() && (j < active || (allowWagon && reserveAccessible)); ++j) {
            const auto &p = party[j];
            if ((p.character == 10 ? 2u : p.character) == who && (p.stats.hp || allowFallen))
                return true;
        }
        return false;
    }

    const Carrier *member(unsigned record) const {
        for (auto &p : party)
            if (p.stats.record == record)
                return &p;
        return nullptr;
    }
    const Carrier *byAppearance(unsigned model, bool includeReserve) const {
        for (unsigned i = 0; i < party.size() && (includeReserve || i < active); ++i)
            if (party[i].appearance == baseAppearance(model & 4095))
                return &party[i];
        return nullptr;
    }
    const Carrier *recipient(const Award &a) const {
        if (a.kind == Award::Kind::restoreRecord)
            return member(a.selector);
        if (a.kind == Award::Kind::levels)
            return selected(a.selector);
        if (a.kind == Award::Kind::heroStrength)
            for (auto &p : party)
                if (p.character == 0)
                    return &p;
        return nullptr;
    }
    std::optional<unsigned> after(const Award &a) const {
        auto capped = [&](unsigned old, unsigned limit) {
            return old >= limit ? limit : old + std::min(limit - old, a.amount);
        };
        if (a.kind == Award::Kind::casinoCoins)
            return capped(casinoCoins, coinLimit);
        if (auto *p = recipient(a)) {
            if (a.kind == Award::Kind::heroStrength)
                return capped(p->strength, 255);
            if (a.kind == Award::Kind::levels)
                return capped(p->stats.level, p->levelLimit);
        }
        return {};
    }
    const Carrier *selected(unsigned selector) const {
        if (selector & 16384)
            return byAppearance(selector, true);
        unsigned rank = selector & 15;
        return rank < party.size() ? &party[rank] : nullptr;
    }
    // Apply the instruction to a copy of one member's displayed vitals.
    // An absent rank is unavailable. Enabling a guest alone creates no HP.
    std::optional<Recovery::Result> preview(const Recovery &r, unsigned rank) const {
        if (rank >= party.size())
            return {};
        auto &who = party[rank];
        bool applies = true;
        if (r.kind == Recovery::Kind::active)
            applies = rank < active;
        if (r.kind == Recovery::Kind::one || r.kind == Recovery::Kind::revive) {
            if (r.selector & 16384)
                applies = byAppearance(r.selector, true) == &who;
            else
                applies = rank == (r.selector & (r.kind == Recovery::Kind::one ? 15 : 4095));
        }
        if (!applies)
            return Recovery::Result{who.stats.hp, who.stats.mp};
        return r.apply(who.stats);
    }
    unsigned inBag(unsigned id) const {
        for (auto &x : bag)
            if (x.id == id)
                return x.count;
        return 0;
    }
    // Literal item counts. Only the native condition below allows a
    // substitute item or excludes an inaccessible reserve by default.
    unsigned count(unsigned id, bool includeReserve = true) const {
        unsigned n = inBag(id);
        for (unsigned i = 0; i < party.size() && (includeReserve || i < active); ++i)
            n += party[i].count(id);
        return n;
    }
    std::optional<bool> test(const Instruction &i) const {
        if (!stamp.generation)
            return {};
        auto &v = i.operands;
        switch (i.opcode) {
        case 306:
        case 307:
        case 308:
        case 309:
        case 310:
        case 311:
        case 312:
        case 351:
        case 390:
            return museum ? museum->test(i) : std::nullopt;
        case 247:
            return anyLiving(false, true);
        case 257:
            return !anyLiving(false, false);
        case 405:
            return anyLiving(true, false);
        case 260:
            return heroInventoryFull;
        case 379:
            return accompanies(v[1], v[0] == 1, v[2] != 0);
        case 399: {
            auto *c = selected(v[0]);
            if (!c)
                return false;
            // The naming screen pads the four double-byte cells with a marker.
            auto name = c->stats.name.substr(0, 8);
            for (size_t k = 0; k + 1 < name.size(); k += 2)
                if (name.substr(k, 2) == "\x81\x96") {
                    name = name.substr(0, k);
                    break;
                }
            return !name.empty() && name == i.literal;
        }
        case 419:
            if (v[0] >= party.size())
                return {};
            return !party[v[0]].stats.hp;
        }
        if (i.opcode == 288 || i.opcode == 289) {
            if (!active || active > party.size())
                return {};
            const bool healthy = std::all_of(party.begin(), party.begin() + active,
                                             [](const Carrier &c) { return c.stats.hp != 0; });
            return healthy == (i.opcode == 289);
        }
        if (i.opcode == 212 || i.opcode == 213 || i.opcode == 371) {
            auto *c = selected(v[0]);
            if (!c)
                return {};
            const auto &p = c->stats;
            if (i.opcode == 371)
                return p.items.back() != 0;
            if (i.opcode == 213) {
                switch (v[1]) {
                case 0:
                    return p.mp == 0;
                case 1:
                    return p.mp == p.maxMp;
                case 2:
                    return p.mp != p.maxMp;
                default:
                    return {};
                }
            }
            switch (v[1]) {
            case 0:
                return p.hp == 0;
            case 1:
                return p.hp && p.hp <= p.maxHp / 4;
            case 2:
                return p.hp == p.maxHp;
            case 3:
                return p.hp != p.maxHp;
            case 4:
                return p.hp && p.hp != p.maxHp;
            default:
                return {};
            }
        }
        if (i.opcode == 245)
            return scriptCompare(v[0] ? int(party.size()) : int(active), v[1],
                                 std::bit_cast<int8_t>(uint8_t(v[2])));
        if (i.opcode == 249)
            return byAppearance(v[0], v[1] != 0) != nullptr;
        if (i.opcode == 229 || i.opcode == 287) {
            auto *p = byAppearance(v[0], v[1] != 0);
            return bool(p && p->stats.hp) == (i.opcode == 229);
        }
        auto item = ItemEvent::read(i);
        if (!item || !item->id || item->id >= Rules::itemCount)
            return {};
        using K = ItemEvent::Kind;
        switch (item->kind) {
        case K::present:
        case K::presentIncludingReserve:
        case K::absent: {
            const bool reserve = reserveAccessible || item->kind == K::presentIncludingReserve;
            bool found = count(item->id, reserve) || (item->id == 232 && count(233, reserve));
            return found != (item->kind == K::absent);
        }
        case K::carried:
        case K::notCarried: {
            auto *p = selected(item->parameter);
            if (!p)
                return {};
            return bool(p->count(item->id)) == (item->kind == K::carried);
        }
        default:
            return {};
        }
    }
};
} // namespace bianca
