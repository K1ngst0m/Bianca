#pragma once
#include "cartridge.hpp"
#include "menu.hpp"
#include "ds_overlay.hpp"
#include "text_layout.hpp"
#include "../engine/native.hpp"
#include "../engine/encounter.hpp"
#include "../engine/encounter_reader.hpp"
#include "../engine/field.hpp"
#include "../engine/story.hpp"
#include "../engine/line.hpp"
#include "../engine/supplies.hpp"
#include "../engine/travel_reader.hpp"
#include "bride.hpp"
#include "family_text.hpp"
#include "story_labels.hpp"
#include "../engine/bride_adapter.hpp"
#include "../engine/household.hpp"

namespace companions {
using namespace bianca;
// Only bridge milestones for which the host has a counterpart. These are
// intervals, not a second story interpreter or writable progress flags.
inline std::optional<bool> milestone(const Story &story, unsigned gate, bool debora) {
    if (!gate)
        return false;
    switch (gate) {
    case 64:
        return story.test(Milestone::alcapa);
    case 66:
        return story.test(Milestone::nightExpedition);
    case 68:
        return story.test(Milestone::castleTrap);
    case 81:
        return story.test(Milestone::hauntedCastleCleared);
    case 83:
        return story.test(Milestone::leavingAlcapa);
    case 89:
        return story.test(Milestone::fairyJoined);
    case 92:
        return story.test(Milestone::lockBook);
    case 96:
        return story.test(Milestone::iceQueenDefeated);
    case 97:
        return story.test(Milestone::fluteRecovered);
    case 101:
    case 107:
    case 108:
        return story.test(Milestone::springRestored);
    case 133:
        return story.test(Milestone::henryJoined);
    case 134:
    case 136:
    case 137:
    case 141:
    case 144:
        return story.test(Milestone::abbeyWelcome);
    case 152:
    case 153:
        return story.test(Milestone::daleKey);
    case 164:
    case 166:
        return story.test(Milestone::towerOpened);
    case 168:
    case 170:
        return story.test(Milestone::mirrorRecovered);
    case 172:
    case 174:
        return story.test(Milestone::impostorDefeated);
    case 191:
        return story.test(Milestone::sabrecatReunion);
    case 218:
        return story.test(Milestone::biancaRejoined);
    case 227:
        return story.test(Milestone::waterRing);
    case 228:
        return story.test(Milestone::biancaChosen);
    case 230:
        return story.test(Milestone::spouseChosen);
    case 235:
        return story.test(Milestone::biancaRoute);
    case 236:
    case 601: {
        // Use the saved family identity to disambiguate the household gate.
        auto route = story.test(Milestone::floraRoute);
        if (!route)
            return {};
        return *route && (debora == (gate == 601));
    }
    case 238:
        return story.test({638, "gl"});
    case 239:
        return story.test(Milestone::shipGranted);
    case 240:
        return story.test(Milestone::mountainCollapse);
    case 242:
        return story.test(Milestone::mountainRecovery);
    case 251:
    case 252:
        return story.test(Milestone::royalTrial);
    case 256:
    case 257:
        return story.test(Milestone::royalInsignia);
    case 275:
        return story.test(Milestone::searchForWife);
    case 297:
        return story.test(Milestone::secondGeneration);
    case 300:
        return story.test(Milestone::spouseJoined);
    case 352:
        return story.test(Milestone::familyExpedition);
    case 359:
        return story.test(Milestone::zoomElHeaven);
    case 373:
        return story.test(Milestone::mineCartRoute);
    case 376:
        return story.test(Milestone::sunkenCastle);
    case 377:
    case 382:
        return story.test(Milestone::missingOrb);
    case 396:
        return story.test(Milestone::fairyPalace);
    case 399:
        return story.test(Milestone::pastVillage);
    case 402:
    case 406:
        return story.test(Milestone::goldOrb);
    case 410:
        return story.test(Milestone::skyCastleRaised);
    case 415:
    case 417:
        return story.test(Milestone::jarRequest);
    case 420:
    case 421:
        return story.test(Milestone::watchtowerSummons);
    case 422:
    case 423:
        return story.test(Milestone::watchtowerVictory);
    case 434:
        return story.test(Milestone::towerGonze);
    case 438:
    case 440:
        return story.test(Milestone::dragonOrb);
    case 450:
        return story.test(Milestone::greatTemple);
    case 451:
        return story.test(Milestone::wifeReturned);
    case 453:
        return story.test(Milestone::royalReunion);
    case 481:
    case 483:
        return story.test(Milestone::darkWorld);
    case 487:
        return story.test(Milestone::finalGemaEncounter);
    case 488:
        return story.test(Milestone::parentsFarewell);
    case 504:
        return story.test(Milestone::reinhartChildrenReunited);
    case 550:
    case 551:
        return story.test(Milestone::cleared);
    default:
        return {};
    }
}
struct Group {
    std::array<bool, 256> present{};
    std::array<Text, 8> names;
    std::map<unsigned, Text> monsters;
    // The face archive puts Pippin at 12, then three hair colors for
    // each twin. The kitten and the great sabrecat follow at 19 and 20.
    unsigned son = 13, daughter = 16;
    bool debora;
    const Library &script;
    Group(const Library &lib, const View &v, const Supplies &team, const Story &story, bool isDebora)
        : debora(isDebora), script(lib) {
        // Children retain their family portraits while their mother is away.
        if (debora || story.test(Milestone::floraRoute) == true) {
            son = debora ? 15 : 14;
            daughter = debora ? 18 : 17;
            names[5] = lib.speakers[debora ? 7 : 6];
        } else if (story.test(Milestone::biancaRoute) == true)
            names[5] = lib.speakers[2];
        // Automatic speakers must be alive and active, but the people named in
        // the line may be riding in the wagon.
        for (const auto &a : team.party) {
            unsigned token = 0;
            switch (a.character) {
            case 0:
                token = 1;
                break;
            case 6:
                token = 2;
                break;
            case 7:
                token = 3;
                break;
            case 16:
            case 17:
                token = 4;
                break;
            }
            if (token)
                names[token] = lib.name(a.stats.name);
        }
        auto member = [&](unsigned i) { return lib.name(team.party[i].stats.name); };
        for (unsigned i = 0; i < team.active; i++) {
            auto &a = team.party[i];
            auto id = speaker(a.character);
            if (!a.stats.hp || !id) continue;
            present[id] = true;
            if (id >= 18) monsters.try_emplace(id, member(i));
        }
        if (names[1].empty())
            for (auto &a : v.party)
                if (!a.record)
                    names[1] = lib.name(a.name);
        for (auto guest : team.guestModels)
            if (baseAppearance(guest & 4095) == 52)
                present[5] = true;
    }
    unsigned speaker(unsigned character) const {
        switch (character) {
        case 5: return debora ? 7 : 6;
        case 6: return 13;
        case 7: return 14;
        case 10: return 2;
        default: return (character >= 1 && character <= 9) ||
                        (character >= 16 && character <= 85) ? character : 0;
        }
    }
    int face(unsigned actor, unsigned era) const {
        switch (actor) {
        case 1:
            return 3;
        case 2:
            return era == 0 ? 4 : 5;
        case 3:
            return 6;
        case 4:
            return era == 0 ? 7 : 8;
        case 6:
            return 9;
        case 7:
            return 10;
        case 8:
            return 11;
        case 9:
            return 12;
        case 13:
            return son;
        case 14:
            return daughter;
        default:
            return actor >= 16 && actor <= 85 ? actor + 3 : 0;
        }
    }
    bool fill(Page &p, unsigned actor) const {
        for (auto *t : {&p.name, &p.line}) {
            Text result;
            for (uint16_t c : *t) {
                if (c >= 16 || (script.korean && korean::particle(c)))
                    result.push_back(c);
                else if (c == 6 && monsters.contains(actor) && !monsters.at(actor).empty()) {
                    auto &name = monsters.at(actor);
                    result.insert(result.end(), name.begin(), name.end());
                } else if (c < names.size() && !names[c].empty())
                    result.insert(result.end(), names[c].begin(), names[c].end());
                else
                    return false;
            }
            if (script.korean)
                korean::settle(result, script.glyphs);
            t->swap(result);
        }
        return !p.line.empty();
    }
};
// Read the current item table, including its translated or expanded copy.
// Only the names change when switching scripts. Never modify inventory data.
inline void observeItems(detail::Game game) {
    using namespace ds_overlay;
    static std::array<std::string, std::size(story::articles)> last{};
    static const unsigned blank =
        ps2::os::env("DQ5_LANGUAGE") == "ko" ? typography::TextDecoder::koreanSpace : 0;
    bool changed = !labels();
    for (unsigned i = 1; i < last.size(); ++i) {
        auto label = detail::ItemTable::label(game.m, i);
        if (last[i] != label) {
            changed = true;
            last[i] = label;
        }
    }
    if (!changed) return;
    auto index = std::make_shared<Names>();
    for (unsigned i = 1; i < last.size(); ++i) {
        auto id = story::articles[i];
        if (!id) continue;
        auto label = key(last[i], blank);
        if (label.size() < 2) continue;
        auto [entry, fresh] = index->emplace(std::move(label), id);
        if (!fresh && entry->second != id) entry->second = 0;
    }
    std::lock_guard guard(namesMutex);
    names = std::move(index);
}

inline void observeBattle(const Session &s, detail::Game game, bool debora) {
    const auto &view = s.view();
    const auto *lib = library();
    Story story;
    Supplies team;
    if (!lib || view.scene != Scene::battle || !s.story(view.stamp, story) || !story.era() ||
        !s.supplies(view.stamp, team)) {
        ds_overlay::party = 0;
        return;
    }
    Group group(*lib, view, team, story, debora);
    const auto era = unsigned(*story.era());
    const detail::EncounterReader battle(game.m);
    unsigned faces = 0;
    for (unsigned i = 0; i < 4; ++i) {
        // Order pointers change on wagon swaps. Fallen members still have
        // a status panel even though they cannot speak in Party Chat.
        const auto record = battle.partyRecord(i);
        if (!record) continue;
        const auto *member = team.member(*record);
        if (!member) continue;
        unsigned icon = member->character ? group.face(group.speaker(member->character), era) : (era ? 2 : 1);
        if (icon && icon < 96) faces |= (icon | (member->stats.hp ? 0 : 128)) << (i * 8);
    }
    ds_overlay::party = faces;
}

struct Director {
    std::string area;
    Scene scene{Scene::unknown};
    uint64_t generation{};
    uint32_t trigger{}, lastLine{};
    std::map<unsigned, unsigned> uses;
    std::array<unsigned, 256> spoken{};
    unsigned turn{};
    bianca::detail::BrideAdapter bride;
    bool day(const View &v) const { return !v.clock || v.clock->phase != Clock::Phase::night; }
    PartyList pending;
    void consume(unsigned actor, unsigned message) {
        spoken[actor] = ++turn;
        ++uses[message];
        std::fprintf(stderr, "[party] %s selected speaker %u page %u\n", area.c_str(), actor, message);
    }
    void chat(const Library &lib, const View &v, const Story &story, const Group &team,
              std::optional<Realm> realm = {}, Choice *preview = nullptr) {
        if (!story.era())
            return;
        auto location = v.map;
        if (v.scene == Scene::world) {
            if (!realm)
                return;
            location = *realm == Realm::surface ? "world" : *realm == Realm::fairy ? "fairy" : "dark";
        }
        auto era = unsigned(*story.era());
        if (story.test(Milestone::endingJourney) == true)
            era = 3;
        const Rule *best = nullptr;
        Page chosen;
        std::array<unsigned, 4> bestOrder{};
        for (const auto &r : lib.rules) {
            if (!team.present[r.actor] || (r.era != era && r.era != 4))
                continue;
            if (r.era == 4) {
                if (r.actor < 16 || r.actor > 85)
                    continue;
            } else {
                if (r.area() != location)
                    continue;
                if (r.trigger && r.trigger != trigger)
                    continue;
                // Contextual topics without a message number can describe a
                // particular landmark. Do not fire them anywhere in a town.
                if (!r.trigger && r.type == 6 && v.scene != Scene::world)
                    continue;
                if (r.period && r.period != (day(v) ? 2 : 4))
                    continue;
                if (r.start && milestone(story, r.start, team.debora) != true)
                    continue;
                if (r.stop && milestone(story, r.stop, team.debora) != false)
                    continue;
                auto matches = [&](unsigned t, unsigned id) {
                    if (!t)
                        return true;
                    if (t == 1 || t == 2)
                        return milestone(story, id, team.debora) == (t == 1);
                    return false;
                };
                if (!matches(r.check, r.a) || !matches(r.second, r.b))
                    continue;
            }
            auto count = uses.contains(r.message) ? uses.at(r.message) : 0u;
            // Let everyone with a fresh topic speak before another turn.
            // A new response to an NPC still takes precedence.
            std::array<unsigned, 4> order{r.era == 4            ? 2u
                                          : r.trigger && !count ? 0u
                                                                : 1u,
                                          count, spoken[r.actor], r.key};
            if (best && order >= bestOrder)
                continue;
            auto page = lib.chat(r.message);
            if (!team.fill(page, r.actor))
                continue;
            best = &r;
            bestOrder = order;
            chosen = std::move(page);
        }
        if (best) {
            const unsigned lastActor = best->actor;
            Speech speech{std::move(chosen), team.face(lastActor, era)};
            for (unsigned i = 1; i < 12 && best->message <= UINT32_MAX - i; ++i) {
                unsigned id = best->message + i;
                auto it = lib.pages.find(id);
                if (lib.topicStarts.contains(id) || it == lib.pages.end())
                    break;
                auto reply = lib.chat(id);
                if (!team.fill(reply, lastActor))
                    break;
                int portrait = 0;
                // Portrait identity always comes from the untouched cartridge.
                if (it->second.name == lib.pages.at(best->message).name || reply.name == speech.page.name)
                    portrait = speech.icon;
                else
                    for (unsigned a = 1; a < lib.speakers.size(); ++a)
                        if (!it->second.name.empty() && lib.speakers[a] == it->second.name) {
                            portrait = team.face(a, era);
                            break;
                        }
                speech.replies.push_back({std::move(reply), portrait});
            }
            if (preview) {
                preview->message = best->message;
                preview->speech = std::move(speech);
                return;
            }
            consume(lastActor, best->message);
            publish(std::move(speech));
        } else if (!preview) {
            Page quiet;
            quiet.line = lib.literal(lib.japanese || lib.korean ? U"\u2026\u2026" : U"...");
            publish({std::move(quiet)});
        }
    }
    void accept(uint64_t chosen) {
        if (chosen && (chosen >> 8) == pending.token && (chosen & 255) < pending.rows.size()) {
            auto &row = pending.rows[chosen & 255];
            if (!row.speech.page.line.empty()) consume(row.actor, row.message);
            pending = {};
        }
    }
    void offers(const Library &lib, const View &v, const Story &story, const Supplies &team, const Group &group,
                std::optional<Realm> realm) {
        // Snapshot the offers on the game thread. Reading a menu never spends a topic.
        static uint64_t serial = 0;
        pending = {};
        pending.token = ++serial;
        auto add = [&](unsigned id, Text name, bool reserve, bool living) {
            if (!id) return;
            Choice row;
            row.actor = id;
            row.reserve = reserve;
            row.accessible = !reserve || team.reserveAccessible;
            row.alive = living;
            if (name.empty() && id < lib.speakers.size()) name = lib.speakers[id];
            row.name = std::move(name);
            if (row.alive && row.accessible) {
                auto single = group;
                single.present.fill(false);
                single.present[id] = true;
                if (id >= 18) single.monsters[id] = row.name;
                chat(lib, v, story, single, realm, &row);
                if (!row.speech.page.name.empty()) row.name = row.speech.page.name;
            }
            pending.rows.push_back(std::move(row));
        };
        for (unsigned i = 0; i < team.party.size(); ++i) {
            auto &a = team.party[i];
            add(group.speaker(a.character), lib.name(a.stats.name), i >= team.active, a.stats.hp != 0);
        }
        if (group.present[5]) add(5, {}, false, true);
    }
    void tick(const Session &s, uint8_t *memory) {
        const auto &lib = *library();
        const auto &v = s.view();
        detail::GuestActor::beginRoom =
            lib.pages.contains(40057) ? detail::FamilyEvents::prepareCast : nullptr;
        const auto stamp = v.stamp;
        bool ask = request.exchange(false);
        bool pick = choosing.exchange(false);
        auto chosen = selected.exchange(0);
        if (generation != stamp.generation || area != v.map || scene != v.scene) {
            if (generation != stamp.generation) {
                bride.restore();
            }
            pending = {};
            if (generation) {
                ready = false;
                pick = ask = false;
            }
            generation = stamp.generation;
            area = v.map;
            scene = v.scene;
            uses.clear();
            spoken.fill(0);
            turn = 0;
            trigger = lastLine = 0;
            bianca::detail::guest.reset();
        }
        accept(chosen);
        if (v.scene == Scene::battle) {
            bride.battle(lib, memory, FamilyText{lib, (s.language() == "en" || s.language() == "es" || s.language() == "it")});
            return;
        }
        if (v.scene != Scene::field && v.scene != Scene::world)
            return;
        auto cursor = bride.cursor(memory);
        if (v.message.state && cursor != lastLine) {
            trigger = 0;
            Line line;
            if (s.line(stamp, line) && line.key.source == Source::scenario) {
                lastLine = cursor;
                trigger = detail::SceneBank::prompt({{memory, detail::BrideAdapter::size}}, line.key.message,
                                                    line.key.page);
                if (!trigger) {
                    auto cue = lib.cue(area, line.key.message);
                    if (cue < 500000)
                        trigger = cue;
                }
            }
        }
        if (!v.message.state)
            lastLine = 0;
        if (area == "snf3a") {
            const bool english = s.language() == "en" || s.language() == "es" || s.language() == "it";
            detail::Household::cabin(memory, v.owner == Owner::movement, guestColors, [&](unsigned id) {
                // Older US imports already contain these pages in the full
                // English script, even though the chat subset omitted them.
                if (lib.official && !lib.pages.contains(id)) {
                    const auto &table = story::words().table;
                    if (auto row = table.find(id); row != table.end())
                        return story::Words::format(row->second, "@\x8f\x97@", !english);
                }
                return FamilyText{lib, english}(id);
            });
        }
        auto inHall = area == "mhm1f1";
        const bool neighbors = detail::Household::hearsNews(area) && lib.pages.contains(9873);
        if (!ask && !inHall && !neighbors && area != "mhm1f2" && area != "saout" && !bride.interested(memory))
            return;
        Story story;
        if (!s.story(stamp, story))
            return;
        if (inHall || area == "saout") {
            if (inHall && story.test(Milestone::suitorMeeting) == false &&
                story.test(Milestone::adulthood) == true)
                bianca::detail::FamilyEvents::invitation(memory, FamilyText{lib, (s.language() == "en" || s.language() == "es" || s.language() == "it")});
            Field hall;
            bool eligible = !inHall ? story.test(Milestone::secondGeneration) == false
                                    : story.test(Milestone::spouseChosen) == false && s.field(stamp, hall) &&
                                          bride.atChoice(story, hall);
            bianca::detail::GuestEvents::stage(
                memory, !inHall, eligible,
                [&](bool boat) {
                    auto lines = sceneText(lib, boat, (s.language() == "en" || s.language() == "es" || s.language() == "it"));
                    if (!boat && lib.pages.contains(11496) && lib.pages.contains(11497) &&
                        lib.pages.contains(11498)) {
                        FamilyText text{lib, (s.language() == "en" || s.language() == "es" || s.language() == "it")};
                        for (unsigned id : {11496u, 11497u, 11498u})
                            lines.emplace(id, text(id));
                    }
                    return lines;
                },
                guestColors);
        }
        if (area == "mhm1f2" && !bride.chosen(memory))
            bianca::detail::Household::visit(memory, story, v.party, v.owner == Owner::movement, guestColors,
                                             FamilyText{lib, (s.language() == "en" || s.language() == "es" || s.language() == "it")});
        if (v.scene == Scene::field && !bride.chosen(memory) && lib.pages.contains(9873)) {
            const bool family = story.test(Milestone::floraRoute) == true;
            const bool finale = family && story.test(Milestone::endingJourney) == true;
            if ((inHall && finale) ||
                (neighbors && (area == "cdf4"    ? family
                               : area == "mimf1" ? finale
                                                 : story.test(Milestone::spouseChosen) == false)))
                detail::Household::news(memory, area, FamilyText{lib, (s.language() == "en" || s.language() == "es" || s.language() == "it")});
        }
        bride.update(lib, s, story, memory, familyColors, FamilyText{lib, (s.language() == "en" || s.language() == "es" || s.language() == "it")});
        if ((!ask && !pick) || v.owner != Owner::movement || ready)
            return;
        Field field;
        if (!s.field(stamp, field) || !field.freeMovement)
            return;
        Supplies team;
        if (!s.supplies(stamp, team))
            return;
        Group group(lib, v, team, story, bride.chosen(memory));
        auto realm = v.scene == Scene::world ? detail::worldRealm({{memory, detail::BrideAdapter::size}}) : std::nullopt;
        if (!pick) return chat(lib, v, story, group, realm);
        offers(lib, v, story, team, group, realm);
        std::lock_guard guard(lock);
        list = pending;
        next = {};
        ready = true;
    }
};
inline Director director;
inline bool active(uint8_t *ram) {
    story::labels.update(ram);
    // Replays without the PC title menu opt in by supplying the library.
    // Retain existing families from before the log carried a mode.
    using detail::Adventure;
    auto mode = Adventure::read(ram);
    const bool use = library() && (mode == Adventure::remaster || mode == Adventure::debora ||
                                  (mode == Adventure::unmarked && (!books::enabled() || director.bride.chosen(ram))));
    if (use != chatEnabled.load()) {
        chatEnabled = use;
        if (!use) {
            detail::GuestActor::beginRoom = nullptr;
            detail::guest.reset();
            director = {};
            request = choosing = false;
            selected = 0;
            ready = false;
        }
    }
    if (!use && !detail::GuestActor::needsExpansion(ram))
        detail::Wardrobe::fallback(ram);
    return use;
}
} // namespace companions
