#pragma once
#include "program.hpp"
#include "field.hpp"
#include "supplies.hpp"
#include <map>

namespace bianca {
// Native party conversations have a producer and a separate dispatch
// program. Keys are local to the program. Neither key is a message ID.
struct Reaction {
    struct Offer {
        unsigned pc;
        unsigned model;
        bool contextual;
    };
    unsigned key{};
    std::optional<unsigned> branch, target;
    std::vector<Offer> offers;

    std::optional<unsigned> model() const {
        if (offers.empty())
            return {};
        auto first = offers.front().model;
        for (auto &offer : offers)
            if (offer.model != first)
                return {};
        return first;
    }

    // The model identifies the party member whose response was requested.
    // Other characters may speak during a response.
    enum class Guest { maria, dragon };
    std::optional<Guest> guest() const {
        auto who = model();
        if (who && baseAppearance(*who) == 52)
            return Guest::maria;
        if (who == 23)
            return Guest::dragon;
        return {};
    }
    std::optional<Character> companion() const {
        auto who = model();
        if (!who)
            return {};
        switch (baseAppearance(*who)) {
        case 65:
            return Character::father;
        case 67:
            return Character::bianca;
        case 31:
            return Character::fairy;
        case 51:
            return Character::prince;
        case 74:
            return Character::flora;
        case 69:
            return Character::son;
        case 71:
            return Character::daughter;
        case 72:
            return Character::sancho;
        case 16:
            return Character::soldier;
        default:
            return {};
        }
    }
};

class Reactions {
    std::map<unsigned, Reaction> byKey;
    std::optional<unsigned> refresh_, dispatch_;
    Reaction &slot(unsigned key) {
        auto &r = byKey[key];
        r.key = key;
        return r;
    }

  public:
    // Also usable on an offline Program. No data is borrowed from it.
    explicit Reactions(const Program &program) {
        for (auto &e : program.entries()) {
            if (e.object)
                continue;
            if (e.channel == 32)
                refresh_ = e.pc;
            if (e.channel == 33)
                dispatch_ = e.pc;
        }
        for (auto &i : program.instructions()) {
            auto &args = i.operands;
            if (i.opcode == 236 || i.opcode == 237)
                slot(args[1]).offers.push_back({i.pc, args[0] & 4095, i.opcode == 237});
        }
        if (dispatch_)
            program.visit(*dispatch_, [this](const Instruction &i) {
                if (i.opcode != 235)
                    return;
                auto &r = slot(i.operands[0] & 4095);
                if (r.branch) {
                    r.target.reset();
                    return;
                }
                r.branch = i.pc;
                r.target = i.target;
            });
    }
    Reactions() = default;
    auto refresh() const { return refresh_; }
    auto dispatch() const { return dispatch_; }
    const auto &entries() const { return byKey; }
    const Reaction *find(unsigned key) const {
        auto it = byKey.find(key);
        return it == byKey.end() ? nullptr : &it->second;
    }
};

struct ReactionEvent {
    enum class Kind { match, offer, contextual, clear, remove };
    Kind kind;
    unsigned key{}, model{};
    static std::optional<ReactionEvent> read(const Instruction &i) {
        auto &v = i.operands;
        switch (i.opcode) {
        case 235:
            return ReactionEvent{Kind::match, v[0] & 4095};
        case 236:
        case 237:
            return ReactionEvent{i.opcode == 236 ? Kind::offer : Kind::contextual, v[1], v[0] & 4095};
        case 324:
            return ReactionEvent{Kind::clear};
        case 325:
            return ReactionEvent{Kind::remove, v[0]};
        default:
            return {};
        }
    }
};
struct Conversation {
    struct Option {
        unsigned key, model;
        bool contextual;
        bool operator==(const Option &) const = default;
    };
    std::vector<Option> options; // priority list first, preserving order within each list
    unsigned uses{};
    bool contextual{};
    Stamp stamp{};
    uint32_t step{}, refreshed{};
    bool filterByParty{};

    // These operations apply to an owned observation only. A request to
    // refresh starts a script, so existing options cannot predict its result.
    bool canRefresh() const { return uses < 3; }
    uint32_t elapsed() const { return step - refreshed; }
    bool advance(uint32_t steps) {
        step += steps;
        if (elapsed() < 16)
            return false;
        clearContext();
        return true;
    }
    bool beginRefresh() {
        if (!canRefresh())
            return false;
        std::erase_if(options, [](const Option &o) { return !o.contextual; });
        return true;
    }
    enum class Result { added, removed, cleared, absent, fallen, full, noMatch, unavailable };
    Result apply(const ReactionEvent &event, const Supplies &team) {
        using K = ReactionEvent::Kind;
        if (event.kind == K::clear) {
            clearContext();
            return Result::cleared;
        }
        if (event.key > 32767)
            return Result::unavailable;
        if (event.kind == K::remove) {
            bool removed = false;
            // At most the first duplicate in each list is consumed.
            for (bool priority : {false, true}) {
                auto it = std::find_if(options.begin(), options.end(), [&](auto &o) {
                    return o.contextual == priority && o.key == event.key;
                });
                if (it == options.end())
                    continue;
                options.erase(it);
                removed = true;
            }
            return removed ? Result::removed : Result::noMatch;
        }
        if ((event.kind != K::offer && event.kind != K::contextual) || event.model > 4095)
            return Result::unavailable;
        if (filterByParty) {
            if (!stamp.generation || stamp != team.stamp || team.active > team.party.size() ||
                team.active > 4)
                return Result::unavailable;
            auto model = baseAppearance(event.model);
            bool member = false;
            for (unsigned i = 0; i < team.active; ++i) {
                auto &p = team.party[i];
                if (p.appearance != model)
                    continue;
                if (!p.stats.hp)
                    return Result::fallen;
                member = true;
                break;
            }
            auto guest = [&](uint16_t id) { return baseAppearance(id & 4095) == model; };
            if (!member && !std::any_of(team.guestModels.begin(), team.guestModels.end(), guest))
                return Result::absent;
        }
        bool priority = event.kind == K::contextual;
        if (priority && !contextual) {
            clearContext();
            contextual = true;
        }
        auto first = std::find_if(options.begin(), options.end(), [](auto &o) { return !o.contextual; });
        if ((priority ? first - options.begin() : options.end() - first) >= 300)
            return Result::full;
        options.insert(priority ? first : options.end(), Option{event.key, event.model, priority});
        return Result::added;
    }

    // The archive indexes each companion separately, folding costumes.
    std::optional<unsigned> topic(unsigned model, unsigned index) const {
        for (auto &o : options) {
            if (baseAppearance(o.model) != baseAppearance(model))
                continue;
            if (!index)
                return o.key;
            --index;
        }
        return {};
    }

  private:
    void clearContext() {
        std::erase_if(options, [](const Option &o) { return o.contextual; });
        contextual = false;
        refreshed = step;
        uses = 0;
    }
};
// Evidence for a single pass through the registration program.
struct TopicRefresh {
    struct Guard {
        unsigned pc;
        bool matched;
    };
    struct Attempt {
        unsigned pc;
        ReactionEvent event;
        Conversation::Result result;
    };
    Conversation offers;
    std::vector<Guard> guards;
    std::vector<Attempt> attempts;
    std::vector<ScriptFlag> writes;
};
} // namespace bianca
