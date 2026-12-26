#pragma once
#include "reactions.hpp"

namespace bianca {
// A topic can remain in the archive after its offer has expired. Two
// separate 300-entry lists remember how often a response has been used.
struct TopicHistory {
    enum class Scope { map, overworld, shared };
    struct Topic {
        unsigned slot{}, key{};
        std::optional<unsigned> character;
        unsigned uses{};
        bool contextual{}, active{};
        Scope scope{};
        std::string map;
        bool operator==(const Topic &) const = default;
    };
    struct Selection {
        std::vector<Topic> candidates;
        // One word at the native draw, after the registration script.
        const Topic *pick(uint32_t word) const & {
            return candidates.empty() ? nullptr : &candidates[(word & 0xffffff) % candidates.size()];
        }
        const Topic *pick(uint32_t) const && = delete;
    };
    Stamp stamp{};
    Scope scope{};
    std::string map;
    std::vector<Topic> records;

    // Supply the refreshed offers, not the stale list from before the game
    // started its registration script. An empty result list means the
    // native selector would fall back to a separate activity.
    std::optional<Selection> preview(const Conversation &talk, const Supplies &team) const {
        if (!stamp.generation || stamp != talk.stamp || stamp != team.stamp || team.active > 4 ||
            team.active > team.party.size() || talk.options.size() > 600 || records.size() > 600 ||
            (scope == Scope::map && map.empty()))
            return {};
        Selection result;
        if (!talk.canRefresh() || talk.options.empty())
            return result;
        std::map<unsigned, Topic> known;
        for (auto &t : records) {
            if (t.slot >= 300 || t.uses > 3 || !known.emplace(t.slot + (t.contextual ? 0 : 300), t).second)
                return {};
        }
        // The native selector uses the first matching character definition.
        // Guests with no definition are a valid topic with a missing ID.
        bool guest = std::any_of(team.guestModels.begin(), team.guestModels.end(), [](unsigned raw) {
            switch (baseAppearance(raw & 4095)) {
            case 23:
            case 31:
            case 51:
            case 52:
            case 67:
                return true;
            default:
                return false;
            }
        });
        auto present = [&](std::optional<unsigned> id) {
            if (guest)
                return true;
            for (unsigned j = 0; j < team.active; ++j) {
                unsigned who = team.party[j].character;
                if (id == (who == 10 ? 2u : who))
                    return true;
            }
            return false;
        };
        std::array<bool, 600> eligible{};
        std::array<unsigned, 2> count{};
        // During the native validity pass the lookup scope is reset
        // once per list. A shared key changes it for later rows too.
        std::array<bool, 2> shared{};
        for (auto &o : talk.options) {
            if (o.key > 32767 || o.model > 4095 || ++count[o.contextual] > 300)
                return {};
            auto id = std::find(team.appearances.begin(), team.appearances.end(), baseAppearance(o.model));
            std::optional<unsigned> who;
            if (id != team.appearances.end())
                who = unsigned(id - team.appearances.begin());
            unsigned first = o.contextual ? 0 : 300, slot = first + 300;
            auto group = o.key >= 500 ? Scope::shared : scope;
            for (unsigned i = first; i < first + 300; ++i) {
                auto r = known.find(i);
                if (r == known.end()) {
                    slot = std::min(slot, i);
                    continue;
                }
                auto &old = r->second;
                if (old.key == o.key && old.character == who && old.scope == group &&
                    (group != Scope::map || old.map == map)) {
                    slot = i;
                    break;
                }
            }
            if (slot >= first + 300)
                continue;
            known.try_emplace(slot, Topic{slot - first, o.key, who, 0, o.contextual, true, group,
                                          group == Scope::map ? map : std::string{}});
            shared[o.contextual] |= o.key >= 500;
            if (o.key >= 500 || !shared[o.contextual])
                eligible[slot] = present(who);
        }
        // Stable slot order breaks ties within a list. The contextual list
        // wins equal minimum use counts, even when its first slot is later.
        unsigned minimum = 3;
        for (auto &[i, t] : known) {
            if (!eligible[i] || t.uses >= 3 || t.uses > minimum)
                continue;
            if (t.uses < minimum) {
                result.candidates.clear();
                minimum = t.uses;
            } else if (!result.candidates.empty() && result.candidates.front().contextual != t.contextual)
                continue;
            t.active = true;
            result.candidates.push_back(t);
        }
        return result;
    }
};
} // namespace bianca
