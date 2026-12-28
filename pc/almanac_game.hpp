#pragma once
#include "almanac.hpp"
#include "../engine/containers.hpp"
#include "../engine/native.hpp"
#include "../engine/bestiary.hpp"
#include "../engine/rules.hpp"
#include "../engine/travel.hpp"
#include "ps2/os.hpp"
#include <future>
#include <set>

namespace almanac {
// Only immutable registration metadata is cached. All progress comes from
// the current game, including state restores that leave the card intact.
inline const bianca::local::Directory *directory() try {
    using namespace ps2::os;
    static auto work = std::async(std::launch::async, [] {
        try {
            auto disc = env("BIANCA_LOG_DISC");
            return bianca::local::chestDirectory(path(disc.empty() ? env("BIANCA_FONT_DISC") : disc),
                                                 env("DQ5_LANGUAGE"));
        } catch (const std::exception &e) {
            std::fprintf(stderr,"[journey] Cannot index the disc: %s\n",e.what());
            return bianca::local::Directory{};
        }
    }).share();
    return work.wait_for(std::chrono::seconds(0)) == std::future_status::ready ? &work.get() : nullptr;
} catch (const std::exception &e) {
    static const bianca::local::Directory unavailable;
    std::fprintf(stderr,"[journey] Index unavailable: %s\n",e.what());
    return &unavailable;
}
inline void publish(Page result) {
    std::lock_guard guard(lock);
    snapshot = std::move(result);
    ready = true;
}
inline void capture(const bianca::Session &session, bianca::detail::Game game) try {
    using namespace bianca;
    if (!requested) return;
    const auto *index = directory();
    if (!index || !requested.exchange(false)) return;
    auto stamp = session.view().stamp;
    Story story;
    Travel travel;
    Bestiary book;
    Recruitment team;
    Rules rules;
    Page result;
    if (!session.story(stamp, story)) { std::fprintf(stderr,"[journey] No active log at tick %llu\n",(unsigned long long)stamp.tick); return; }
    result.valid = true;
    session.rules(stamp,rules);
    bool roster = session.recruitment(stamp,team);
    result.recruited = roster;
    if (session.bestiary(stamp,book)) {
        for (unsigned id = 0; id < book.monsterCount; ++id) {
            auto *m = book.monster(id);
            if (!m) continue;
            auto owned = roster && m->recruitCharacter && m->recruitCharacter < team.owned.size() ? unsigned(team.owned[m->recruitCharacter]) : 0;
            if (!game.encountered(id) && !owned) continue;
            auto item = m->drop ? rules.item(m->drop) : std::nullopt;
            result.creatures.push_back({m->name,item ? item->name : "",m->hp,m->mp,m->attack,m->defense,
                 m->agility,m->experience,m->gold,m->dropDenominator().value_or(0),
                 book.recruitDenominator(id,0).value_or(0),owned});
        }
    }
    bool zh = session.language() == "zh";
    std::set<std::string> visited;
    std::map<std::string,Area> places;
    auto mark = [&](std::string key, int realm = -1) {
        auto name = game.place(key,zh);
        if (name.empty()) return;
        visited.insert(key.substr(0,2));
        places[name].name = name;
        if (realm >= 0) places[name].realm = realm;
    };
    if (session.travel(stamp,travel)) {
        result.explored = travel.explored;
        for (auto &pin : travel.pins)
            if (pin.discovered) mark(pin.pattern, int(pin.realm()));
    }
    auto here = session.view().scene == Scene::field ? std::string(game.map()) : std::string{};
    if (!here.empty()) mark(here);

    result.indexed = index && !index->empty();
    if (index) {
        for (const auto &[flag,box] : *index) {
            auto &t = box.prize;
            bool opened = t.depleted(story).value_or(false);
            if (!opened && !visited.contains(box.area.substr(0,2))) continue;
            auto name = game.place(box.area,zh);
            if (name.empty() || (!opened && !places.contains(name) && box.area != here)) continue;
            auto &place = places[name];
            place.name = name;
            if (opened) {
                ++place.opened;
                if (t.kind == Treasure::Kind::trap) ++place.traps;
            } else if (!t.unlocked(story).value_or(false)) ++place.conditional;
            else ++place.remaining;
        }
    }
    for (auto &[name,place] : places) result.regions.push_back(std::move(place));
    std::fprintf(stderr,"[journey] %zu creatures, %zu places, %zu chest flags\n",
         result.creatures.size(),result.regions.size(), index ? index->size() : 0);
    publish(std::move(result));
} catch (const std::exception &e) {
    std::fprintf(stderr,"[journey] Records unavailable: %s\n",e.what());
    publish({});
}
}
