#pragma once
#include "program.hpp"
#include <algorithm>
#include <array>

namespace bianca {
// All identifiers are inventory item IDs. Scores come from the active edition.
struct Souvenir {
    uint16_t item;
    int16_t floor;
    int8_t first, repeat, bonus;
};
struct Exhibition {
    std::array<Souvenir, 33> catalog{};
    std::array<std::array<uint16_t, 12>, 4> floors{};
    unsigned carriedKinds{}, rating{};
    std::optional<bool> collectionComplete;

    unsigned displayed(unsigned item) const {
        unsigned n = 0;
        if (item)
            for (auto &floor : floors)
                n += unsigned(std::count(floor.begin(), floor.end(), item));
        return n;
    }
    const Souvenir *lookup(unsigned item) const {
        if (item)
            for (auto &s : catalog)
                if (s.item == item)
                    return &s;
        return nullptr;
    }
    struct Assessment {
        int score{};
        unsigned count{}, distinct{};
        unsigned rank() const {
            return score >= 400 ? 5 : score >= 350 ? 4 : score >= 220 ? 3 : score >= 80 ? 2 : 1;
        }
        bool completeDisplay() const { return rank() == 5 && count == 26 && count == distinct; }
    };
    // Basement items count towards the collection but earn no points.
    // Duplicate pricing starts on the first scored floor.
    std::optional<Assessment> assess() const {
        Assessment a;
        std::array<bool, 33> all{}, scored{};
        for (unsigned floor = 0; floor < floors.size(); ++floor) {
            for (auto id : floors[floor]) {
                if (!id)
                    continue;
                auto *s = lookup(id);
                if (!s)
                    return {};
                auto k = size_t(s - catalog.data());
                ++a.count;
                if (!all[k])
                    ++a.distinct;
                all[k] = true;
                if (!floor)
                    continue;
                a.score +=
                    (scored[k] ? s->repeat : s->first) + s->bonus + std::min(0, int(s->floor) - int(floor));
                scored[k] = true;
            }
        }
        return a;
    }
    std::optional<bool> test(const Instruction &i) const {
        switch (i.opcode) {
        case 306:
            return carriedKinds >= i.operands[0];
        case 307:
            return floors[3][0] == i.operands[0];
        case 308:
        case 309: {
            const auto &s = floors[i.opcode - 308];
            return std::any_of(s.begin(), s.end(), [](unsigned id) { return id != 0; });
        }
        // These three events use the stored rank and exactly 21 examples
        // on the scored floors. A fresh appraisal is a different operation.
        case 310:
        case 311:
        case 351: {
            if (rating != 2)
                return false;
            for (unsigned id : {235u, 236u, 229u}) {
                unsigned n = displayed(id) - unsigned(std::count(floors[0].begin(), floors[0].end(), id));
                if (n == 21)
                    return (id == 235 ? 310u : id == 236 ? 311u : 351u) == i.opcode;
            }
            return false;
        }
        case 312:
            if (auto a = assess())
                return a->completeDisplay();
            break;
        case 390:
            return collectionComplete;
        }
        return {};
    }
};
} // namespace bianca
