#pragma once
#include "supplies.hpp"

namespace bianca {
// A scene command registers an offer. The prop directory, rather than
// the instruction stream, determines which registration is active.
struct Treasure {
    enum class Kind { empty, item, gold, trap };
    unsigned object{};
    Flag claimed{};
    Kind kind{};
    unsigned amount{}; // Item ID, gold amount or trap number.
    std::optional<Flag> requiresFlag{};
    static std::optional<Treasure> decode(unsigned object, unsigned bit, int value,
                                          std::optional<unsigned> gate = {}) {
        if (bit >= 10240 || (gate && *gate >= 10240) || value < -32768 || value > 32767)
            return {};
        Treasure t{object, Flag{uint16_t(bit)}};
        if (gate)
            t.requiresFlag = Flag{uint16_t(*gate)};
        if (value > 0) {
            t.kind = Kind::item;
            t.amount = unsigned(value);
        } else if (value <= -1000) {
            t.kind = Kind::gold;
            t.amount = unsigned(-value - 1000);
        } else if (value < 0) {
            t.kind = Kind::trap;
            t.amount = unsigned(-value);
        }
        return t;
    }
    static std::optional<Treasure> read(const Instruction &i) {
        auto &v = i.operands;
        int value = int(uint16_t(v[3]));
        switch (i.opcode) {
        case 130:
        case 132:
            break;
        case 190:
            value = -value;
            break;
        case 191:
        case 228:
            value = -value - 1000;
            break;
        default:
            return {};
        }
        // Both flag checks use global bits. All supported registrations
        // leave the reserved bytes clear.
        bool gated = i.opcode == 132 || i.opcode == 228;
        if (v[1] || (gated && v[4]))
            return {};
        return decode(v[0], v[2], value, gated ? std::optional<unsigned>(v[5]) : std::nullopt);
    }
    std::optional<unsigned> monster() const {
        constexpr unsigned slots[]{69, 93, 98, 109, 54};
        if (kind != Kind::trap || !amount || amount > std::size(slots))
            return {};
        return slots[amount - 1];
    }
    // A depleted container can still be locked. These are separate queries.
    std::optional<bool> depleted(const Story &s) const { return s.test(claimed); }
    std::optional<bool> unlocked(const Story &s) const {
        if (!s.stamp.generation)
            return {};
        if (requiresFlag)
            return s.test(*requiresFlag);
        return true;
    }
};

// Some scripts place a temporary item model near an actor. This does
// not by itself award the item or consume the equipment being displayed.
struct ItemDisplay {
    enum class Kind { article, weapon, holderName };
    Kind kind;
    unsigned selector{};
    std::optional<Subject> relativeTo;
    std::array<float, 3> offset{};
    int ticks{};
    bool deferred{}, chime{};
    unsigned substitution{};
    static std::optional<ItemDisplay> read(const Instruction &i) {
        auto &v = i.operands;
        if (i.opcode == 411) {
            if (!v[0] || v[0] >= Rules::itemCount || v[1] >= 16)
                return {};
            ItemDisplay e{Kind::holderName, v[0], {}};
            e.substitution = v[1];
            return e;
        }
        if (i.opcode != 386 && i.opcode != 418)
            return {};
        if (i.opcode == 418 ? v[0] >= 256 : (!v[0] || v[0] >= Rules::itemCount))
            return {};
        ItemDisplay e{i.opcode == 386 ? Kind::article : Kind::weapon, v[0], Subject::decode(uint16_t(v[4]))};
        for (unsigned j = 0; j < 3; ++j) {
            auto c = i.scalar(1 + j);
            if (!c)
                return {};
            e.offset[j] = *c;
        }
        e.ticks = v[5] == 65535 ? 60 : int16_t(v[5]);
        e.deferred = v[6] == 1;
        e.chime = v[7] == 1;
        return e;
    }
    const Carrier *holderNameSource(const Supplies &s) const {
        if (kind != Kind::holderName || s.party.empty())
            return nullptr;
        for (auto &c : s.party)
            if (c.count(selector))
                return &c;
        return &s.party.front();
    }
    std::optional<unsigned> article(const Supplies &s, const Rules &rules) const {
        if (kind == Kind::article)
            return selector;
        if (kind != Kind::weapon)
            return {};
        auto member = s.member(selector);
        if (!member)
            return {};
        for (unsigned j = 0; j < member->equipped.size(); ++j)
            if (member->equipped[j] != Gear::none) {
                auto id = member->stats.items[j];
                auto def = rules.item(id);
                if (!def)
                    return {};
                if (def->slot == Gear::weapon)
                    return id;
            }
        return {};
    }
};

struct PropAccess {
    enum class Result : int { missingFlag = -3, wrongKey = -2, noKey = -1, open = 0, accepted = 1 };
    unsigned type{};
    std::optional<Treasure> treasure{};
    std::optional<Result> check(const Story &s, const Supplies &items) const {
        if (!s.stamp.generation || items.stamp != s.stamp)
            return {};
        if (treasure) {
            if (!treasure->requiresFlag)
                return Result::open;
            auto ok = treasure->unlocked(s);
            if (!ok)
                return {};
            return *ok ? Result::accepted : Result::missingFlag;
        }
        unsigned lock = type == 15 ? 2 : type == 17 || type == 42 ? 3 : 0;
        if (!lock)
            return Result::open;
        unsigned keys = 0;
        if (items.count(208, items.keysFromReserve))
            keys |= 2;
        if (items.count(209, items.keysFromReserve))
            keys |= 4;
        if (items.count(210, items.keysFromReserve))
            keys |= 14;
        if (s.test(Milestone::lockBook).value_or(false))
            keys |= 32;
        if (!keys)
            return Result::noKey;
        return keys & (1u << lock) ? Result::accepted : Result::wrongKey;
    }
};
} // namespace bianca
