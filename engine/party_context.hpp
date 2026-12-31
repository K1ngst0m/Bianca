#pragma once
#include "field.hpp"
#include "party.hpp"
#include "story.hpp"
#include "scripts.hpp"
#include "topics.hpp"

// Optional host-side bridge. The base player never calls a party extension.
namespace bianca::party {
// One projection per input edge, shared by all authored rules. Keys can
// repeat on other maps. The respondent can differ from the eventual speaker.
struct Responses {
    Stamp stamp;
    std::string map;
    std::map<unsigned, Character> known;

    bool contains(const Session &session, std::string_view location, unsigned key,
                  Character respondent) const {
        const auto &view = session.view();
        auto entry = known.find(key);
        return stamp.generation && stamp == view.stamp && location == map && view.map == map &&
               entry != known.end() && entry->second == respondent;
    }
};

// Project registration and ranking on detached data. Never draw a random
// word or consume the native command. Skip unresolved or ambiguous bindings.
inline std::optional<Responses> responsesAt(const Session &session, Stamp stamp) {
    const auto &v = session.view();
    if (v.stamp != stamp || v.owner != Owner::movement || v.map.empty())
        return {};
    Field field;
    Story story;
    Supplies supplies;
    TopicHistory history;
    Scripts scripts;
    if (!session.field(stamp, field) || !field.freeMovement || !session.story(stamp, story) ||
        !session.supplies(stamp, supplies) || !session.topics(stamp, history) ||
        !session.scripts(stamp, scripts))
        return {};
    auto pass = scripts.refreshTopics(story, supplies);
    if (!pass)
        return {};
    auto ranked = history.preview(pass->offers, supplies);
    if (!ranked)
        return {};
    Responses result{stamp, std::string(v.map), {}};
    for (const auto &topic : ranked->candidates) {
        auto rule = scripts.reactions().find(topic.key);
        if (!rule || !rule->target)
            continue;
        auto who = rule->companion();
        if (who && topic.character == unsigned(*who))
            result.known.emplace(topic.key, *who);
    }
    return result;
}

struct Condition {
    std::string_view name;
    std::span<const Flag> flags;
    std::optional<Character> companion{};
    std::optional<Era> era{};
    std::optional<Route> route{};

    bool matches(const Story &story, const Field &field) const {
        return !name.empty() && story.stamp == field.stamp && story.all(flags) == true &&
               (!era || era == story.era()) && (!route || route == story.route()) &&
               (!companion || field.find(*companion));
    }
};

// Only open a new page on a host-authorized input edge. Bind its language,
// formation, map and progress to that exact observation. Never synthesize pad input.
inline bool beginAt(Party &team, const Session &session, Stamp stamp, std::span<const Condition> rules,
                    Flags assets = {}) {
    const auto &v = session.view();
    if (v.stamp != stamp || v.owner != Owner::movement || team.reading())
        return false;
    Story story;
    Field field;
    if (!session.story(stamp, story) || !session.field(stamp, field) || !field.freeMovement)
        return false;
    std::vector<std::string_view> active;
    for (auto &r : rules)
        if (r.matches(story, field))
            active.push_back(r.name);
    auto lang = session.language();
    if (lang != "en" && lang != "ja" && lang != "zh" && lang != "ar" && lang != "es" && lang != "it" && lang != "ko")
        return false;
    auto language = lang == "ja"   ? Language::ja
                    : lang == "zh" ? Language::zh
                    : lang == "ar" ? Language::ar
                                   : lang == "es" ? Language::es
                                   : lang == "ko" ? Language::ko
                                   : Language::en;
    return team.begin({v.map, active}, language, assets);
}
} // namespace bianca::party
