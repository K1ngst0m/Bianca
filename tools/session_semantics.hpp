#pragma once
#include "../engine/encounter.hpp"
#include "../engine/line.hpp"
#include "../engine/story.hpp"
#include "../engine/stage.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

// Optional QA trace. No script bytes, player names, guest pointers or save
// contents. The script index and order tracker stay local to this probe.
namespace observation {
class Semantics {
    FILE *log{};
    bianca::Round round;
    bianca::Field field;
    bianca::Scripts scripts;
    bianca::Stage stage;
    bianca::Supplies supplies;
    bianca::Encounter battle;
    template <class T> static int number(const std::optional<T> &n) { return n ? int(*n) : -1; }
    static int index(const std::optional<bianca::Combatant> &c) { return c ? int(c->index) : -1; }

  public:
    Semantics() {
        auto *path = std::getenv("BIANCA_SEMANTICS");
        if (path && !(log = std::fopen(path, "wbx")))
            throw std::runtime_error("Cannot create semantic trace");
    }
    ~Semantics() {
        if (log)
            std::fclose(log);
    }
    Semantics(const Semantics &) = delete;
    void sample(const bianca::Session &s) {
        if (!log)
            return;
        const auto &v = s.view();
        auto t = v.stamp;
        std::fprintf(log, "tick %llu %llu %llu\n", (unsigned long long)t.tick,
                     (unsigned long long)t.generation, (unsigned long long)t.sequence);
        bianca::Story story;
        if (s.story(t, story))
            std::fprintf(log, "story %d %d %d %u\n", number(story.era()), number(story.route()),
                         number(story.test(bianca::Milestone::cleared)), story.active);
        if ((v.scene == bianca::Scene::field || v.scene == bianca::Scene::world) && s.field(t, field)) {
            std::fprintf(log, "field %u\n", field.count);
            for (auto &a : field.actors()) {
                if (!a.member && a.interaction == bianca::Interaction::none)
                    continue;
                std::fprintf(log, "actor %u %u %u %d %d %u %u %d %d\n", a.actor.index, a.actor.model,
                             a.actor.slot, a.member ? int(a.member->record) : -1,
                             a.member ? int(a.member->character) : -1, a.animation, a.task,
                             int(a.interaction), int(a.attached));
            }
        }
        if (s.scripts(t, scripts)) {
            auto owner = scripts.interaction();
            auto actor = owner ? scripts.binding(*owner)->actor() : std::nullopt;
            std::fprintf(log, "scripts %d %d %d %zu %zu\n", int(scripts.ticking), number(owner),
                         number(actor), scripts.running.size(), scripts.queue.size());
            if (auto &c = scripts.conversation; c && !c->options.empty())
                std::fprintf(log, "options %zu %u %d\n", c->options.size(), c->uses, int(c->contextual));
            if (auto *r = scripts.selectedReaction())
                std::fprintf(log, "reaction %u %d %d %d\n", r->key, number(r->model()),
                             number(r->companion()), number(r->target));
            auto *stock = s.supplies(t, supplies) ? &supplies : nullptr;
            bool staged = s.stage(t, stage);
            for (auto &f : scripts.running) {
                auto *i = scripts.program().at(f.pc);
                auto guard = bianca::evaluate(f.pc, scripts, story, staged ? &stage : nullptr, stock);
                std::fprintf(log, "fiber %d %u %u %u %u %u %u %d\n", int(f.kind), f.index, f.entry, f.pc,
                             f.wait, f.depth, i->opcode, number(guard));
                if (auto cue = bianca::Direction::read(*i)) {
                    auto *a = staged ? stage.resolve(cue->subject, scripts) : nullptr;
                    std::fprintf(log, "cue %u %u %d %u %d %d %d %zu\n", f.pc, i->opcode,
                                 int(cue->subject.kind), cue->subject.id, a ? int(a->actor) : -1,
                                 a ? int(a->ready()) : -1, a ? number(a->formation) : -1,
                                 a ? a->route.size() : size_t(0));
                }
            }
        }
        bianca::Line line;
        if (s.line(t, line))
            std::fprintf(log, "line %d %u %u %u %d %d %d %d\n", int(line.key.source), line.key.message,
                         line.key.page, line.pages, int(line.speaker.basis),
                         line.speaker.member ? int(line.speaker.member->record) : -1,
                         number(line.speaker.actor), number(line.contact));
        if (v.scene == bianca::Scene::battle && s.encounter(t, battle)) {
            round.observe(battle);
            std::fprintf(log, "turn %u %u %d %d %d\n", battle.state, battle.phase, index(battle.choosing),
                         number(battle.highlightedGroup), index(battle.highlightedAlly));
            if (auto &x = battle.event)
                std::fprintf(log, "event-battle %u %u %d\n", x->id, x->round, number(x->phaseId));
            if (auto &x = battle.settlement)
                std::fprintf(log, "settlement %u %u %d %d %d %d %d\n", x->experience, x->gold,
                             number(x->drop), number(x->recruit), number(x->lootSource),
                             number(x->recruitSource), int(x->scriptedJoin));
            for (auto &enemy : battle.opponents)
                if (enemy)
                    std::fprintf(log, "opponent %u %u %u %u %u %d %d\n", unsigned(enemy->fighter.index),
                                 enemy->initial, enemy->current, enemy->hp, enemy->mp, int(enemy->copied),
                                 number(battle.region));
            if (auto &a = battle.playing) {
                if (a->policy)
                    std::fprintf(log, "policy %u %u\n", unsigned(a->source.index), unsigned(*a->policy));
                auto *o = round.choice(t, a->source);
                std::fprintf(log, "action %u %d %d %d %d %d %u\n", unsigned(a->source.index), int(a->kind),
                             a->code, number(a->id), o ? number(o->group) : -1, o ? index(o->ally) : -1,
                             a->count);
                for (auto &z : a->effects())
                    std::fprintf(log, "effect %d %d %d %d %d\n", index(z.source), index(z.target), z.action,
                                 z.value, z.result);
            }
        }
        if (std::ferror(log))
            throw std::runtime_error("Cannot write semantic trace");
    }
};
} // namespace observation
