// Local event provenance. This tool does not run a game, write an image,
// extract resources or print encoded dialogue.
#include "../src/disc.hpp"
#include "../engine/branches.hpp"
#include "../engine/bestiary.hpp"
#include "../engine/stage.hpp"
#include "../engine/scenarios.hpp"
#include "../engine/voices.hpp"
#include "../engine/travel.hpp"
#include "../engine/wild.hpp"
#include "../engine/events.hpp"
#include "../engine/screen.hpp"
#include "../engine/camera.hpp"
#include "scene_data.hpp"
#include <charconv>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
using namespace bianca;
using std::cout;
using std::runtime_error;
using std::string_view;

constexpr auto usage =
    "scene-query --disc PATH [--audit | --skill ID | --article ID]\n"
    "scene-query --disc PATH [--map NAME] [--flag BANK BIT | --progress | --milestone NAME | --speakers | "
    "--speaker KEY | --message ID | "
    "--item ID | --reaction KEY | --cast | --resident ROLE | --actor MODEL | --path ENTRY PC | --conditions "
    "| --condition NAME | --object ID | --variable ID | --roster | --member MODEL | --treasure | --inventory "
    "| --recovery "
    "| --bounds | --doors | --screen | --sound | --markers | --effects | --actions | --camera | --services | "
    "--service "
    "NAME | "
    "--seller ITEM | "
    "--dialogue "
    "| --wild | --travel | "
    "--destination MAP | "
    "--coverage | --unclassified | --commands | --resources | --awards | --routines | --routine NAME | "
    "--gold | "
    "--battles | --battle ID | --foe ID]";
unsigned integer(string_view s) {
    unsigned v;
    auto x = std::from_chars(s.begin(), s.end(), v);
    if (x.ec != std::errc{} || x.ptr != s.end())
        throw runtime_error(usage);
    return v;
}
struct Query;
void inspectRules(const Query &, const Rules &, const Bestiary &);
struct Query {
    string_view map, kind, conditionName;
    unsigned a{}, b{};
    EventBattles battles;
    Merchants merchants;
    std::string destination;
    void prepare(Disc &disc) {
        if (kind != "--skill" && kind != "--article" && kind != "--audit" && kind != "--foe" &&
            kind != "--battle" && kind != "--battles")
            return;
        auto e = disc.find("DATA/BTL/btldata.dat");
        if (e.size > 32 * 1024 * 1024)
            throw runtime_error("Oversized battle data");
        auto data = disc.load(e);
        if (!battles.load(local::member(data, EventBattles::tag)))
            throw runtime_error("Invalid battle events");
        if (kind == "--audit" || kind == "--skill" || kind == "--article") {
            Rules rules;
            Bestiary bestiary;
            auto people = local::member(data, "CPRA");
            if (!rules.load(people, local::member(data, "IMPR")) ||
                !bestiary.load(people, local::member(data, "ENPR")))
                throw runtime_error("Invalid combat tables");
            inspectRules(*this, rules, bestiary);
        }
    }
    Query(int argc, char **argv) {
        if (argc < 3 || string_view(argv[1]) != "--disc")
            throw runtime_error(usage);
        int pos = 3;
        if (pos < argc && string_view(argv[pos]) == "--map") {
            if (++pos == argc || !*argv[pos])
                throw runtime_error(usage);
            map = argv[pos++];
        }
        if (pos == argc)
            return;
        kind = argv[pos++];
        if (map.empty() && kind == "--audit" && pos == argc)
            return;
        if (map.empty() && (kind == "--skill" || kind == "--article") && pos + 1 == argc) {
            a = integer(argv[pos]);
            return;
        }
        if (kind == "--milestone" && pos + 1 == argc) {
            auto m = milestone(argv[pos]);
            if (!m)
                throw runtime_error("Unknown milestone. List names with --progress.");
            b = unsigned(*m);
            return;
        }
        if ((kind == "--coverage" || kind == "--unclassified" || kind == "--commands" ||
             kind == "--resources" || kind == "--bounds" || kind == "--wild" || kind == "--doors" ||
             kind == "--screen" || kind == "--sound" || kind == "--markers" || kind == "--effects" ||
             kind == "--treasure" || kind == "--actions" || kind == "--camera" || kind == "--dialogue" ||
             kind == "--services" || kind == "--travel" || kind == "--inventory" || kind == "--roster" ||
             kind == "--recovery" || kind == "--routines" || kind == "--awards" || kind == "--gold" ||
             kind == "--battles" || kind == "--conditions" || kind == "--progress" || kind == "--cast" ||
             kind == "--speakers") &&
            pos == argc)
            return;
        if (kind == "--destination" && pos + 1 == argc) {
            auto key = TravelEvent::key(argv[pos]);
            if (!key)
                throw runtime_error(usage);
            destination = *key;
            return;
        }
        if ((kind == "--routine" || kind == "--service" || kind == "--condition" || kind == "--resident" ||
             kind == "--speaker") &&
            pos + 1 == argc && *argv[pos]) {
            conditionName = argv[pos];
            return;
        }
        if (pos == argc)
            throw runtime_error(usage);
        a = integer(argv[pos++]);
        if (kind == "--flag" || kind == "--path") {
            if (pos == argc || (kind == "--path" && map.empty()))
                throw runtime_error(usage);
            b = integer(argv[pos++]);
        } else if (kind != "--seller" && kind != "--member" && kind != "--message" && kind != "--item" &&
                   kind != "--reaction" && kind != "--actor" && kind != "--object" && kind != "--variable" &&
                   kind != "--foe" && kind != "--battle")
            throw runtime_error(usage);
        if (pos != argc || (kind == "--item" && !a))
            throw runtime_error(usage);
    }
    bool matches(const Instruction &i) const {
        if (auto id = i.battle()) {
            if (kind == "--battle")
                return a == *id;
            if (kind == "--foe") {
                auto setup = battles.find(*id);
                return setup && setup->count(a);
            }
        }
        if (kind == "--unclassified")
            return !classified(i);
        if (kind == "--commands")
            return FieldCommand::read(i).has_value();
        if (kind == "--resources")
            return ResourceEvent::read(i).has_value();
        if (kind == "--bounds")
            return BoundaryEvent::read(i).has_value();
        if (kind == "--wild")
            return EncounterSwitch::read(i).has_value();
        if (kind == "--doors")
            return DoorEvent::read(i).has_value();
        if (kind == "--screen")
            return ScreenChange::read(i).has_value();
        if (kind == "--actions")
            return Direction::read(i).has_value();
        if (kind == "--camera")
            return CameraEvent::read(i).has_value();
        if (kind == "--dialogue")
            return DialogueEvent::read(i).has_value();
        if (kind == "--services" || kind == "--service" || kind == "--seller") {
            auto s = Service::read(i);
            if (!s)
                return false;
            if (kind == "--seller") {
                auto shelf = merchants.stock(*s);
                return shelf && shelf->find(a);
            }
            return kind == "--services" || s->name() == conditionName;
        }
        if (kind == "--sound")
            return SoundEvent::read(i).has_value();
        if (kind == "--markers") {
            auto e = VisualEvent::read(i);
            return e && (e->kind == VisualEvent::Kind::mark || e->kind == VisualEvent::Kind::erase);
        }
        if (kind == "--effects")
            return AmbientCue::read(i).has_value() || ModelCue::read(i).has_value() ||
                   FocusEffect::read(i).has_value() || EffectEvent::read(i).has_value() ||
                   VisualEvent::read(i).has_value();
        if (kind == "--treasure")
            return Treasure::read(i).has_value();
        if (kind == "--inventory")
            return ItemEvent::read(i).has_value() || ItemDisplay::read(i).has_value();
        if (kind == "--member") {
            auto r = RosterEvent::read(i);
            return r && r->model == a;
        }
        if (kind == "--travel" || kind == "--destination") {
            auto e = TravelEvent::read(i);
            return e && (destination.empty() || e->map == destination);
        }
        if (kind == "--roster")
            return RosterEvent::read(i).has_value() || FormationEvent::read(i).has_value();
        if (kind == "--routines" || kind == "--routine") {
            auto r = Routine::read(i);
            return r && (kind == "--routines" || r->name() == conditionName);
        }
        if (kind == "--awards")
            return Award::read(i).has_value();
        if (kind == "--gold")
            return GoldEvent::read(i).has_value();
        if (kind == "--recovery")
            return Recovery::read(i).has_value();
        if (kind == "--object") {
            if (auto e = ItemDisplay::read(i); e && e->relativeTo)
                return e->relativeTo->kind == Subject::Kind::object && e->relativeTo->id == a;
            if (auto e = FocusEffect::read(i); e && !e->release)
                return std::any_of(e->subjects.begin(), e->subjects.end(),
                                   [&](auto s) { return s.kind == Subject::Kind::object && s.id == a; });
            if (auto e = ModelCue::read(i))
                return e->subject.kind == Subject::Kind::object && e->subject.id == a;
            if (auto e = VisualEvent::read(i))
                return e->subject && e->subject->kind == Subject::Kind::object && e->subject->id == a;
            if (auto e = EffectEvent::read(i))
                return e->subject && e->subject->kind == Subject::Kind::object && e->subject->id == a;
            if (auto t = Treasure::read(i))
                return t->object == a;
            if (auto e = CameraEvent::read(i))
                return e->subject && e->subject->kind == Subject::Kind::object && e->subject->id == a;
            if (auto r = RosterEvent::read(i))
                return r->object == a;
            if (auto e = i.objectEvent()) {
                if (e->object == a)
                    return true;
                return e->origin && e->origin->kind == Subject::Kind::object && e->origin->id == a;
            }
            if (auto d = Direction::read(i)) {
                auto match = [&](Subject key) { return key.kind == Subject::Kind::object && key.id == a; };
                return match(d->subject) || (d->other && match(*d->other));
            }
            return false;
        }
        if (kind == "--variable") {
            for (unsigned slot = 0; auto reg = i.variable(slot); ++slot)
                if (reg->index == a)
                    return true;
            return false;
        }
        if (kind == "--condition")
            return i.predicate().name == conditionName || (conditionName == "battle-idle" && i.opcode == 136);
        if (kind == "--flag" || kind == "--milestone") {
            return FlagLinks::read(i).references(a, b);
        }
        if (kind == "--message")
            return i.message() == a;
        if (kind == "--item") {
            if (auto e = ItemDisplay::read(i))
                return e->kind != ItemDisplay::Kind::weapon && e->selector == a;
            if (auto t = Treasure::read(i))
                return t->kind == Treasure::Kind::item && t->amount == a;
            auto item = ItemEvent::read(i);
            return a && ((item && item->id == a) || (i.opcode == 341 && i.operands[0] == a));
        }
        if (kind == "--actor")
            return (i.opcode == 236 || i.opcode == 237) && (i.operands[0] & 4095) == a;
        if (kind == "--reaction")
            return (i.opcode == 235 && (i.operands[0] & 4095) == a) ||
                   ((i.opcode == 236 || i.opcode == 237 || i.opcode == 325) &&
                    i.operands[i.opcode == 325 ? 0 : 1] == a);
        return false;
    }
};

void describe(const Instruction &i) {
    auto &v = i.operands;
    cout << "pc=" << i.pc << " op=" << i.opcode;
    if (auto g = i.predicate())
        cout << " condition=" << g.name;
    if (auto e = BoundaryEvent::read(i); e && i.opcode != 78) {
        constexpr string_view names[]{"add",        "clear",        "skip-exit",     "reset-exits",
                                      "move-group", "permit-party", "restrict-party"};
        cout << " bounds=" << names[unsigned(e->kind)];
        if (!e->label.empty())
            cout << " label=" << e->label;
        if (e->quad)
            cout << " surface=" << (e->quad->surface == Surface::wall ? "wall" : "floor");
        if (e->translation)
            cout << " xyz=" << e->translation->at(0) << "," << e->translation->at(1) << ","
                 << e->translation->at(2);
    } else if (auto e = EncounterSwitch::read(i))
        cout << " encounters=" << (e->enabled ? "allow" : "suspend");
    else if (auto e = DoorEvent::read(i)) {
        constexpr string_view names[]{"none-open?", "any-open?", "open-at",  "open-near-player", "reset",
                                      "block",      "unblock",   "set-open", "set-closed",       "close-at"};
        cout << " door=" << names[unsigned(e->kind)];
        if (e->point)
            cout << " xyz=" << (*e->point)[0] << "," << (*e->point)[1] << "," << (*e->point)[2];
    } else if (auto e = ScreenChange::read(i)) {
        using K = ScreenChange::Kind;
        constexpr string_view names[]{"to-white",   "to-black", "release",
                                      "wait-clear", "tint",     "keep-tint-color"};
        cout << " screen=" << names[unsigned(e->kind)];
        if (e->ticks)
            cout << " ticks=" << e->ticks;
        if (e->kind == K::tint || e->kind == K::retint)
            cout << " alpha=" << e->alpha;
        if (e->kind == K::tint)
            cout << " rgb=" << e->color[0] << "," << e->color[1] << "," << e->color[2];
    } else if (auto e = FocusEffect::read(i)) {
        cout << (e->release ? " release-focus" : " focus-pair") << " ticks=" << e->ticks
             << " radius=" << e->endRadius << " intensity=" << e->endIntensity;
        if (!e->release)
            for (auto s : e->subjects)
                cout << " subject=" << unsigned(s.kind) << "/" << s.id;
    } else if (auto e = SoundEvent::read(i)) {
        constexpr string_view labels[]{"track",   "stop-track", "interrupt",   "wait",
                                       "restore", "effect",     "stop-effect", "deferred-effect"};
        using K = SoundEvent::Kind;
        if (auto r = Routine::read(i))
            cout << " routine=" << r->name() << " selector=" << i.operands[0];
        cout << " sound=" << labels[unsigned(e->kind)];
        if (e->kind == K::deferredEffect || e->kind == K::effect || e->kind == K::stopEffect)
            cout << " group=" << e->group;
        if (e->kind != K::restore && e->kind != K::stopTrack)
            cout << " selector=" << e->selector;
        if (e->kind == K::track || e->kind == K::restore)
            cout << " outgoing=" << e->outgoing << " incoming=" << e->incoming << " mode=" << e->mode;
        else if (e->outgoing)
            cout << " duration=" << e->outgoing;
    } else if (auto e = AmbientCue::read(i)) {
        constexpr string_view kinds[]{"light", "point", "timed", "preset", "stop",
                                      "queue", "start", "reset", "seasons"};
        cout << " ambient=" << kinds[unsigned(e->kind)];
        if (auto r = Routine::read(i))
            cout << " routine=" << r->name();
        if (e->resource)
            cout << " resource=" << e->resource;
        if (e->position)
            cout << " xyz=" << (*e->position)[0] << "," << (*e->position)[1] << "," << (*e->position)[2];
        if (auto d = e->direction())
            cout << " slot=" << e->slot << " direction=" << (*d)[0] << "," << (*d)[1] << "," << (*d)[2];
        if (e->kind == AmbientCue::Kind::light)
            cout << " power=" << e->power << " decay=" << e->decay;
        if (e->kind == AmbientCue::Kind::timed || e->ticks)
            cout << " ticks=" << e->ticks;
    } else if (auto e = ModelCue::read(i)) {
        constexpr string_view kinds[]{"half-turn", "prop-contact", "tint", "attachment"};
        cout << " cue=" << kinds[unsigned(e->kind)] << " subject=" << unsigned(e->subject.kind) << "/"
             << e->subject.id;
        using K = ModelCue::Kind;
        if (e->kind == K::halfTurn)
            cout << " radians-per-tick=" << e->value;
        if (e->kind == K::propContact)
            cout << " prop=" << e->prop << " step=" << e->value;
        if (e->kind == K::attachment)
            cout << " resource=" << e->resource << " offset=";
        if (e->kind == K::tint)
            cout << " ticks=" << e->ticks << " level=" << e->value << " rgb=";
        if (e->kind == K::attachment || e->kind == K::tint)
            cout << e->vector[0] << "," << e->vector[1] << "," << e->vector[2];
    } else if (auto e = VisualEvent::read(i)) {
        constexpr string_view names[]{"mark",         "erase-marker",      "emit",
                                      "stop-emitter", "stop-all-emitters", "follow"};
        using K = VisualEvent::Kind;
        cout << " visual=" << names[unsigned(e->kind)];
        if (e->kind != K::stopAll)
            cout << " key=" << e->key;
        if (e->kind == K::mark) {
            constexpr string_view marks[]{"question", "exclamation", "other"};
            cout << " icon=" << marks[unsigned(markerKind(e->resource))] << " resource=" << e->resource;
        }
        if (e->kind == K::emit)
            cout << " resource=" << e->resource << " variant=" << e->variant;
        if (e->subject)
            cout << " subject=" << unsigned(e->subject->kind) << "/" << e->subject->id;
        if (e->position)
            cout << (e->subject ? " offset=" : " xyz=") << (*e->position)[0] << "," << (*e->position)[1]
                 << "," << (*e->position)[2];
    } else if (auto e = EffectEvent::read(i)) {
        constexpr string_view labels[]{"loop",         "transform",    "reset", "attach",
                                       "channel-flag", "play",         "stop",  "wait",
                                       "advance",      "advance-only", "shake", "position"};
        using K = EffectEvent::Kind;
        cout << " effect=" << labels[unsigned(e->kind)];
        if (e->kind != K::advance)
            cout << " channel=" << e->channel;
        if (e->subject)
            cout << " subject=" << unsigned(e->subject->kind) << "/" << e->subject->id;
        if (e->kind == K::play)
            cout << " bank=" << e->bank;
        if (e->kind == K::channelFlag || e->kind == K::loop || e->kind == K::play)
            cout << " mode=" << e->mode;
        if (e->kind == K::shake)
            cout << " amplitude=" << e->value;
        if (e->ticks)
            cout << " ticks=" << e->ticks;
        if (auto t = e->transform) {
            auto point = [](const auto &p) { cout << p[0] << "," << p[1] << "," << p[2]; };
            cout << " xyz=";
            point(t->position);
            if (e->kind == K::transform) {
                cout << " radians=";
                point(t->radians);
                cout << " scale=";
                point(t->scale);
                cout << " duration=" << t->duration << " mode=" << t->mode;
            }
        }
    } else if (auto e = ItemDisplay::read(i)) {
        using K = ItemDisplay::Kind;
        if (e->kind == K::holderName)
            cout << " item-holder=" << e->selector << " substitution=" << e->substitution;
        else {
            cout << (e->kind == K::article ? " display-item=" : " display-weapon-of=") << e->selector;
            cout << " subject=" << unsigned(e->relativeTo->kind) << "/" << e->relativeTo->id
                 << " ticks=" << e->ticks << " offset=" << e->offset[0] << "," << e->offset[1] << ","
                 << e->offset[2] << " defer=" << e->deferred << " chime=" << e->chime;
        }
    } else if (auto t = Treasure::read(i)) {
        constexpr string_view labels[]{"empty", "item", "gold", "trap"};
        cout << " object=" << t->object << " claimed=" << t->claimed.bit << " " << labels[unsigned(t->kind)]
             << "=" << t->amount;
        if (t->requiresFlag)
            cout << " requires=" << t->requiresFlag->bit;
        if (auto id = t->monster())
            cout << " monster=" << *id;
    } else if (auto e = CameraEvent::read(i)) {
        constexpr string_view names[]{
            "detach",     "follow",       "angles",    "orbit",         "idle",        "focus",
            "eye",        "follow-actor", "pair",      "focus-stopped", "eye-stopped", "orient",
            "projection", "tilt",         "begin-eye", "begin-focus",   "eye-point",   "focus-point",
            "start-eye",  "start-focus",  "buffer"};
        cout << " camera=" << names[unsigned(e->kind)];
        if (e->subject)
            cout << " subject=" << unsigned(e->subject->kind) << "/" << e->subject->id;
        if (e->eye) {
            auto &p = *e->eye;
            cout << " eye=" << p[0] << "," << p[1] << "," << p[2];
        }
        if (e->focus) {
            auto &p = *e->focus;
            cout << " focus=" << p[0] << "," << p[1] << "," << p[2];
        }
        if (e->duration || e->eye || e->focus)
            cout << " ticks=" << e->duration;
        if (e->angle)
            cout << " degrees=" << e->angle;
        if (e->mode)
            cout << " mode=" << e->mode;
        if (e->argument)
            cout << " argument=" << e->argument;
    } else if (auto f = i.flag()) {
        constexpr string_view verbs[]{"set?", "clear?", "set", "clear", "toggle"};
        cout << " flag=" << f->bank << "/" << f->bit << " " << verbs[unsigned(f->access)];
    } else if (auto e = TravelEvent::read(i)) {
        constexpr string_view names[]{"place-leader",
                                      "clear-path",
                                      "waypoint",
                                      "follow-path",
                                      "lock-controls",
                                      "release-controls",
                                      "wait-arrival",
                                      "enable-exit-checks",
                                      "disable-exit-checks",
                                      "transfer",
                                      "keep-xz",
                                      "reset-xz",
                                      "keep-height",
                                      "reset-height",
                                      "contact-on",
                                      "contact-off",
                                      "to-world",
                                      "arrived?",
                                      "set-return",
                                      "return-service",
                                      "override-return",
                                      "location-label",
                                      "remember-stop",
                                      "set-phase",
                                      "trail-point",
                                      "refresh-trail",
                                      "place-followers",
                                      "regroup"};
        cout << " travel=" << names[unsigned(e->kind)];
        if (e->kind == TravelEvent::Kind::trailPoint)
            cout << " point=" << e->mode;
        if (e->kind == TravelEvent::Kind::placeFollowers)
            cout << " duration=" << e->mode;
        if (e->kind == TravelEvent::Kind::rememberStop)
            cout << " flag=" << e->mode;
        if (auto phase = e->phase()) {
            constexpr string_view names[]{"day", "night", "dawn", "dusk"};
            cout << " phase=" << names[unsigned(*phase)];
        }
        if (!e->map.empty())
            cout << " map=" << e->map;
        if (e->position) {
            auto &p = *e->position;
            cout << " xyz=" << p[0] << "," << p[1] << "," << p[2];
        }
        if (i.opcode == 120 || i.opcode == 330 || i.opcode == 122)
            cout << " mode=" << e->mode << " service=" << e->service;
    } else if (auto e = i.objectEvent()) {
        using K = ObjectEvent::Kind;
        constexpr string_view names[]{"enabled?", "disabled?", "enable", "disable",
                                      "place",    "relative",  "variant"};
        cout << " object=" << e->object << " " << names[unsigned(e->kind)];
        if (e->kind == K::variant) {
            cout << " mode=" << e->mode;
            if (auto c = e->controls()) {
                cout << " fixed-facing=" << c->fixedFacing << " manual-look=" << c->manualLook;
                if (c->animationGate)
                    cout << " animation-gate=" << *c->animationGate;
            }
        }
        if (e->origin)
            cout << " origin=" << unsigned(e->origin->kind) << "/" << e->origin->id;
        if (e->kind == K::relative || e->kind == K::place)
            cout << " xyz=" << e->position[0] << "," << e->position[1] << "," << e->position[2];
    } else if (i.variable()) {
        using K = Variable::Kind;
        constexpr string_view names[]{
            "assign",       "add",           "compare", "living",     "appraisal",          "scene-value",
            "battle-turns", "queue-message", "note",    "extra-note", "collection-complete"};
        for (unsigned slot = 0; auto reg = i.variable(slot); ++slot) {
            cout << " variable=" << reg->index << " " << names[unsigned(reg->kind)];
            if (reg->kind == K::compare) {
                constexpr string_view comparisons[]{">", ">=", "<", "<=", "=="};
                cout << " " << (reg->mode < 5 ? comparisons[reg->mode] : "?");
            }
            if (reg->kind == K::assign || reg->kind == K::add || reg->kind == K::compare)
                cout << " " << reg->operand;
            if (reg->kind == K::living)
                cout << " wagon=" << reg->mode;
        }
    } else if (auto order = FormationEvent::read(i)) {
        cout << " formation=" << (order->group == FormationEvent::Group::family ? "family" : "people")
             << " active="
             << (order->solo          ? "solo"
                 : order->sizeToGroup ? "group"
                                      : "keep");
        if (order->minimum)
            cout << " minimum=" << order->minimum;
    } else if (auto r = RosterEvent::read(i)) {
        constexpr string_view names[]{"join-resident", "guest-resident", "add",          "remove",
                                      "queue-removal", "order",          "set-guest",    "remove-guest",
                                      "create-cub",    "name-cub",       "restore-order"};
        cout << " roster=" << names[unsigned(r->kind)];
        if (r->object)
            cout << " object=" << *r->object;
        if (r->model)
            cout << " model=" << *r->model;
        if (r->rank)
            cout << " rank=" << *r->rank;
        if (r->deferred)
            cout << " deferred";
    } else if (auto r = Routine::read(i)) {
        for (auto w : r->writes())
            cout << " sets=" << w.bank << "/" << w.bit;
        if (auto page = r->menuPage())
            cout << " page=" << *page;

        cout << " routine=" << r->name() << " selector=" << i.operands[0];
    } else if (auto e = Award::read(i)) {
        constexpr string_view names[]{"casino-coins", "hero-strength", "levels", "restore-record"};
        cout << " award=" << names[unsigned(e->kind)];
        if (e->kind != Award::Kind::restoreRecord)
            cout << " amount=" << e->amount;
        if (e->kind == Award::Kind::levels)
            cout << " selector=" << e->selector;
        if (e->kind == Award::Kind::restoreRecord)
            cout << " record=" << e->selector;
    } else if (auto x = GoldEvent::read(i)) {
        if (x->kind == GoldEvent::Kind::adjust)
            cout << " gold=" << x->delta;
        else
            cout << " halve-gold";
    } else if (auto r = Recovery::read(i)) {
        constexpr string_view targets[]{"one", "active", "all", "rest", "revive"};
        constexpr string_view amounts[]{"full", "half", "quarter", "one"};
        constexpr string_view resources[]{"hp", "mp", "both"};
        cout << " recovery=" << targets[unsigned(r->kind)] << " " << resources[unsigned(r->resource)] << " "
             << amounts[unsigned(r->amount)];
        if (r->kind == Recovery::Kind::one || r->kind == Recovery::Kind::revive)
            cout << " selector=" << r->selector;
        if (r->livingOnly)
            cout << " living-only";
        if (r->charge)
            cout << " charge";
    } else if (auto event = ItemEvent::read(i)) {
        constexpr string_view verbs[]{
            "present?",        "absent?",         "held?",      "not-held?",
            "award",           "remove",          "add-to-bag", "present-with-reserve?",
            "grant-and-equip", "grant-to-record", "store-all",  "store-loose",
            "discard-all"};
        cout << " item=" << event->id << " " << verbs[unsigned(event->kind)]
             << " parameter=" << event->parameter;
    } else if (auto fight = i.battle())
        cout << " battle=" << *fight;
    else if (auto id = i.message())
        cout << " message=" << *id;
    else if (auto cmd = DialogueEvent::read(i)) {
        using K = DialogueEvent::Kind;
        constexpr string_view names[]{"page",
                                      "choice",
                                      "wait",
                                      "close",
                                      "service",
                                      "position",
                                      "first-option",
                                      "second-option",
                                      "alternate-choice",
                                      "name-entry",
                                      "auxiliary",
                                      "restricted",
                                      "literal",
                                      "item-notice",
                                      "last-item-name",
                                      "first-living-name",
                                      "set-window",
                                      "clear-window",
                                      "guest-name",
                                      "guest-message",
                                      "prefix",
                                      "number",
                                      "member-name"};
        cout << " dialogue=" << names[unsigned(cmd->kind)];
        if (cmd->service) {
            auto s = *cmd->service;
            cout << " service=" << s.name() << " chapter=" << s.chapter << " town=" << s.town;
        } else if (cmd->kind == K::position)
            cout << " x=" << cmd->x << " y=" << cmd->y;
        else if (cmd->kind == K::itemNotice)
            cout << " item=" << cmd->index << " value=" << cmd->value;
        else if (i.format != "-" && i.opcode != 34)
            cout << " index=" << cmd->index << " value=" << cmd->value;
    } else if (auto e = FieldCommand::read(i)) {
        cout << " command=" << e->name() << " value=" << e->value;
        if (e->kind == FieldCommand::Kind::gravity || e->kind == FieldCommand::Kind::resetGravity)
            cout << " acceleration=" << e->acceleration;
        if (e->kind == FieldCommand::Kind::blend)
            cout << " ticks=" << e->ticks;
        if (e->kind == FieldCommand::Kind::layer)
            cout << " enabled=" << e->enabled;
    } else if (auto e = ResourceEvent::read(i)) {
        if (e->kind == ResourceEvent::Kind::cache)
            cout << " cache-resource";
        else if (e->kind == ResourceEvent::Kind::flush)
            cout << " flush-cache";
        else
            cout << " ignored-hint=" << e->hint;
    } else if (i.opcode == 235)
        cout << " reaction=" << (v[0] & 4095);
    else if (i.opcode == 236 || i.opcode == 237)
        cout << " offer=" << v[1] << " model=" << (v[0] & 4095)
             << (i.opcode == 237 ? " contextual" : " normal");
    else if (i.opcode == 325)
        cout << " remove-offer=" << v[0];
    else if (i.opcode == 324)
        cout << " clear-context";
    else if (i.opcode == 229 || i.opcode == 287 || i.opcode == 249)
        cout << " model=" << (v[0] & 4095) << " reserve=" << v[1]
             << (i.opcode == 249   ? " present?"
                 : i.opcode == 229 ? " alive?"
                                   : " absent-or-fallen?");
    else if (auto cue = Direction::read(i)) {
        cout << " action=" << cue->name() << " subject=" << unsigned(cue->subject.kind) << "/"
             << cue->subject.id;
        if (cue->other)
            cout << " other=" << unsigned(cue->other->kind) << "/" << cue->other->id;
        using K = Direction::Kind;
        switch (cue->kind) {
        case K::linkActor:
            cout << " offset=" << cue->xyz[1] << " distance=" << cue->xyz[2];
            break;
        case K::bob:
            cout << " amplitude=" << cue->value << " degrees=" << cue->xyz[1];
            break;
        case K::enqueuePose:
            cout << " yaw=" << cue->value;
            [[fallthrough]];
        case K::pathPoint:
        case K::move:
            cout << " xyz=" << cue->xyz[0] << "," << cue->xyz[1] << "," << cue->xyz[2]
                 << " axes=" << cue->axes;
            break;
        case K::groundReference:
        case K::tilt:
        case K::lookAngles:
            cout << " pair=" << cue->xyz[0] << "," << cue->xyz[2];
            break;
        case K::opacity:
        case K::fade:
        case K::rotate:
        case K::face:
        case K::height:
        case K::vectorMotion:
            cout << " first=" << cue->xyz[0] << "," << cue->xyz[1] << "," << cue->xyz[2]
                 << " second=" << cue->secondary[0] << "," << cue->secondary[1] << "," << cue->secondary[2];
            break;
        case K::modelTurn:
        case K::playbackRate:
        case K::launch:
        case K::turnRate:
        case K::verticalVelocity:
        case K::roll:
            cout << " value=" << cue->value;
            break;
        default:
            break;
        }
        if (cue->duration)
            cout << " duration=" << cue->duration;
        if (cue->kind == K::spin || cue->kind == K::animation || cue->variant)
            cout << " variant=" << cue->variant;
        if (cue->kind == K::groundMode || cue->kind == K::contact || cue->kind == K::axisMask ||
            cue->kind == K::animationGate || cue->kind == K::groundProjection ||
            cue->kind == K::residentThroughObstacle || cue->kind == K::propThroughObstacle ||
            cue->kind == K::modelEffect || cue->kind == K::modelChannel || cue->kind == K::animationSteps ||
            cue->mode)
            cout << " mode=" << cue->mode;
        if (cue->argument)
            cout << " argument=" << cue->argument;
    } else
        for (size_t j = 0; j < i.format.size(); ++j) {
            if (i.format[j] == 's' || (i.target && j + 1 == i.format.size()))
                continue;
            cout << " arg" << j << "=";
            if (auto scalar = i.scalar(j))
                cout << *scalar;
            else
                cout << v[j];
        }
    if (i.target)
        cout << " target=" << *i.target;
}

// Follow references rather than equating a policy ID with a skill ID.
// All queries below report structural data only, including on an error.
void inspectRules(const Query &q, const Rules &rules, const Bestiary &bestiary) {
    bool audit = q.kind == "--audit";
    auto describe = [](Use u) {
        cout << " effect=" << impactName(u.family()) << " code=" << u.effect
             << " selector=" << (u.target & 255) << " channel=" << unsigned(u.channel())
             << " empowered=" << u.empowered();
    };
    if (q.kind == "--skill") {
        auto s = rules.skill(q.a);
        if (!s)
            throw runtime_error("Unknown skill");
        cout << "skill=" << s->id;
        describe(s->use);
        cout << " field=" << s->field() << " battle=" << s->battle() << " mp=" << s->mp
             << " party=" << s->party.low << "," << s->party.high << " monsters=" << s->monsters.low << ","
             << s->monsters.high << "\n";
    }
    if (q.kind == "--article") {
        auto item = rules.item(q.a);
        if (!item)
            throw runtime_error("Unknown article");
        cout << "article=" << item->id;
        describe(item->use);
        cout << " consumable=" << item->consumable << " gear=" << unsigned(item->slot)
             << " attack=" << item->bonuses.attack() << " defense=" << item->bonuses.defense()
             << " agility=" << item->bonuses.agility() << "\n";
    }
    unsigned people = 0, lessons = 0, actions = 0;
    std::set<unsigned> policies, effects;
    for (unsigned id = 0; id < Rules::peopleCount; ++id) {
        auto profile = rules.character(id);
        if (!profile)
            continue;
        ++people;
        for (auto l : profile->progression) {
            if (!rules.skill(l.skill))
                throw runtime_error("Unknown skill in a learning table");
            ++lessons;
            if (q.kind == "--skill" && l.skill == q.a)
                cout << "character=" << id << " level=" << l.level << "\n";
        }
        for (auto item : profile->loadout) {
            if (item && !rules.item(item))
                throw runtime_error("Unknown initial article");
            if (q.kind == "--article" && item == q.a)
                cout << "character=" << id << " loadout=1\n";
        }
    }
    for (unsigned id = 0; id < Bestiary::monsterCount; ++id) {
        auto m = bestiary.monster(id);
        if (!m || (m->drop && !rules.item(m->drop)))
            throw runtime_error("Invalid enemy or drop");
        if (q.kind == "--article" && m->drop == q.a)
            cout << "monster=" << id << " drop=1\n";
        unsigned slot = 0;
        for (auto policy : m->actions) {
            auto action = enemyPlan(policy);
            bool skill = action.kind == OrderKind::skill, item = action.kind == OrderKind::item;
            if (action.kind == OrderKind::unknown || (skill && (!action.id || !rules.skill(*action.id))) ||
                (item && (!action.id || !rules.item(*action.id))))
                throw runtime_error("Unknown enemy action");
            if (((q.kind == "--skill" && skill) || (q.kind == "--article" && item)) && action.id == q.a)
                cout << "monster=" << id << " slot=" << slot << " policy=" << policy << "\n";
            ++slot;
            ++actions;
            policies.insert(policy);
        }
    }
    if (!audit)
        return;
    auto check = [&](Use u) {
        if (u.family() == Impact::unknown)
            throw runtime_error("Unclassified effect " + std::to_string(u.effect));
        effects.insert(u.effect);
    };
    for (unsigned i = 1; i < Rules::skillCount; ++i)
        check(rules.skill(i)->use);
    for (unsigned i = 1; i < Rules::itemCount; ++i)
        check(rules.item(i)->use);
    cout << "characters=" << people << " lessons=" << lessons << " skills=" << Rules::skillCount - 1
         << " articles=" << Rules::itemCount - 1 << " effects=" << effects.size()
         << " enemies=" << Bestiary::monsterCount << " pools=" << Bestiary::areaCount << " slots=" << actions
         << " policies=" << policies.size() << " event-battles=" << q.battles.entries().size() << "\n";
}
struct Report {
    unsigned targets{}, pages{}, unboundReactions{};
    void audit(const Program &p, const Query &q, local::Block data, string_view language) {
        std::set<unsigned> ids;
        local::messages(data, (language == "en" || language == "es" || language == "it"), [&](unsigned id, unsigned, string_view) {
            ++pages;
            ids.insert(id);
        });
        for (auto &i : p.instructions()) {
            if (i.target) {
                if (!p.at(*i.target))
                    throw runtime_error("Invalid branch destination");
                ++targets;
            }
            if (auto id = i.message(); id && !ids.contains(*id))
                throw runtime_error("Missing scene message");
            if (auto id = i.battle(); id && !q.battles.find(*id))
                throw runtime_error("Missing battle event");
        }
    }

    unsigned scenes{}, objects{}, entries{}, flags{}, messages{}, offers{}, responses{}, matches{};
    std::set<unsigned> forms;
    std::map<unsigned, unsigned> gaps;
    unsigned sites{};
    void printCoverage() const {
        cout << "sites=" << sites << " classified=" << matches << " unclassified=" << (sites - matches)
             << "\n";
        for (auto [op, n] : gaps)
            cout << "op=" << op << " unclassified=" << n << "\n";
    }
    std::map<unsigned, unsigned> starts;
    void printBattles(const Query &q) {
        for (auto &row : q.battles.entries()) {
            if ((q.kind == "--foe" && !row.count(q.a)) || (q.kind == "--battle" && q.a != row.id) ||
                (!q.map.empty() && !starts.contains(row.id)))
                continue;
            cout << "battle=" << row.id << " starts=" << starts[row.id];
            if (row.arena)
                cout << " arena=" << *row.arena;
            for (auto group : row.groups())
                cout << " monster=" << group.monster << "x" << group.count;
            if (row.parameter)
                cout << " parameter=" << *row.parameter;
            cout << " cues=" << row.cues << "\n";
            ++matches;
        }
    }
    std::map<unsigned, unsigned> conditions;
    struct Usage {
        unsigned tests{}, writes{};
        std::map<string_view, unsigned> indirect;
        std::vector<unsigned> setups;
    };
    std::map<unsigned, Usage> progress;
    std::map<string_view, unsigned> roles;
    void cast(string_view name, const Program &p, const Query &q) {
        auto rows = p.objects();
        for (unsigned j = 0; j < rows.size(); ++j) {
            auto person = Resident::read(rows[j]);
            if (!person)
                continue;
            auto a = person->appearance();
            auto key = person->guest ? "guest" : a ? a.role : "unknown";
            if (q.kind == "--cast") {
                ++roles[key];
                ++matches;
                continue;
            }
            if (key != q.conditionName)
                continue;
            ++matches;
            cout << name << " object=" << j << " role=" << key << " definition=" << rows[j].definition;
            if (person->model)
                cout << " model=" << *person->model;
            if (person->guest)
                cout << " guest=" << *person->guest;
            if (!a.costume.empty())
                cout << " costume=" << a.costume;
            for (auto &entry : p.entries())
                if (entry.object == j)
                    cout << " entry=" << entry.pc << "/" << entry.channel;
            cout << "\n";
        }
    }
    void printProgress(Disc &disc, const Query &q) {
        std::array<Bytes, 4> volumes;
        for (unsigned i = 0; i < volumes.size(); ++i) {
            auto e = disc.find("DATA/EVENTFLAG/evflg" + std::to_string(i) + ".dat");
            if (e.size > 1024 * 1024)
                throw runtime_error("Oversized scenario catalog");
            volumes[i] = disc.load(e);
        }
        Scenarios sc;
        if (!sc.load({volumes[0], volumes[1], volumes[2], volumes[3]}))
            throw runtime_error("Invalid scenario catalog");
        for (auto &entry : sc.entries())
            for (auto &flag : entry.sets)
                if (flag.key().region == "gl") {
                    auto &ids = progress[flag.bit].setups;
                    if (ids.empty() || ids.back() != entry.id)
                        ids.push_back(entry.id);
                }
        for (auto &m : milestones)
            progress.try_emplace(unsigned(m.gate));
        // Discovery and track state can be set entirely outside scene code.
        for (unsigned bit = 10000; bit <= 10084; ++bit)
            if (Travel::Pin::fromFlag(bit))
                progress.try_emplace(bit);
        for (unsigned track = 0; track < 51; ++track)
            progress.try_emplace(9500 + track);
        for (auto &[bit, refs] : progress) {
            if (q.kind == "--milestone" && bit != q.b)
                continue;
            auto label = milestoneName(bit);
            cout << "global=" << bit;
            if (!label.empty())
                cout << " milestone=" << label;
            cout << " tests=" << refs.tests << " writes=" << refs.writes << " setups=" << refs.setups.size();
            for (auto [role, n] : refs.indirect)
                cout << " " << role << "=" << n;
            if (auto id = TravelEvent::stop(bit))
                cout << " zoom=" << unsigned(*id);
            if (auto id = Travel::Pin::fromFlag(bit))
                cout << " pin=" << *id;
            if (bit >= 9500 && bit <= 9550)
                cout << " track=" << bit - 9500;
            if (q.kind == "--milestone")
                for (auto id : refs.setups)
                    cout << " setup=" << id;
            cout << "\n";
            if (q.kind == "--progress")
                ++matches;
        }
    }
    void printConditions() const {
        unsigned count = 0;
        for (auto [op, n] : conditions) {
            auto g = condition(op);
            if (!g)
                throw runtime_error("Unknown branch condition " + std::to_string(op));
            cout << "condition=" << g.name << " op=" << op << " uses=" << n << "\n";
            count += n;
        }
        cout << "condition-forms=" << conditions.size() << " uses=" << count << "\n";
    }
    void scene(string_view name, const Program &p, const Query &q) {
        ++scenes;
        objects += p.objects().size();
        entries += p.entries().size();
        if (q.kind == "--cast" || q.kind == "--resident")
            cast(name, p, q);
        Reactions reactions(p);
        for (auto &[key, r] : reactions.entries()) {
            unboundReactions += r.offers.empty() && r.target.has_value();
            offers += r.offers.size();
            responses += !r.offers.empty() && r.target.has_value();
        }
        if (q.kind == "--path") {
            auto path = RouteSearch::find(p, q.a, q.b);
            if (path.result == RouteSearch::Result::limit)
                throw runtime_error("Search limit reached");
            if (path.result == RouteSearch::Result::invalid)
                throw runtime_error("Unknown instruction offset");
            if (path.result == RouteSearch::Result::found)
                ++matches;
            for (auto &step : path.steps) {
                describe(*p.at(step.pc));
                if (step.taken)
                    cout << (*step.taken ? " take" : " skip");
                cout << "\n";
            }
        }
        std::map<unsigned, std::vector<ScriptEntry>> hits;
        for (auto &i : p.instructions()) {
            forms.insert(i.opcode);
            if (q.kind == "--coverage" || q.kind == "--audit") {
                ++sites;
                if (classified(i))
                    ++matches;
                else
                    ++gaps[i.opcode];
            }
            if (auto id = i.battle())
                ++starts[*id];
            if (q.kind == "--conditions" && i.flow != Flow::advance && i.flow != Flow::jump &&
                i.flow != Flow::call && i.flow != Flow::stop && i.flow != Flow::resume) {
                ++conditions[i.opcode];
                ++matches;
            }
            if (auto f = i.flag()) {
                ++flags;
                if (f->bank == 0 && (q.kind == "--progress" || q.kind == "--milestone")) {
                    auto &row = progress[f->bit];
                    if (f->writes())
                        ++row.writes;
                    else
                        ++row.tests;
                }
            }
            if (q.kind == "--progress" || q.kind == "--milestone") {
                auto refs = FlagLinks::read(i);
                for (auto link : refs.entries())
                    if (link.role != FlagLink::Role::direct && link.flag.bank == 0)
                        ++progress[link.flag.bit].indirect[link.name()];
            }
            messages += i.message().has_value();
            if (q.matches(i))
                hits[i.pc];
        }
        if (hits.empty())
            return;
        for (auto &r : p.entries())
            p.visit(r.pc, [&](const Instruction &i) {
                if (auto it = hits.find(i.pc); it != hits.end())
                    it->second.push_back(r);
            });
        for (auto &[pc, owners] : hits) {
            ++matches;
            cout << name << " ";
            describe(*p.at(pc));
            if (q.kind == "--flag" || q.kind == "--milestone") {
                auto refs = FlagLinks::read(*p.at(pc));
                for (auto link : refs.entries())
                    if (link.flag.bank == q.a && link.flag.bit == q.b)
                        cout << " via=" << link.name();
            }
            if (auto event = Service::read(*p.at(pc))) {

                if (auto stock = q.merchants.stock(*event)) {
                    using C = Merchants::Currency;
                    cout << " stock=";
                    for (unsigned j = 0; j < stock->count; j++) {
                        auto &x = stock->offers[j];
                        cout << (j ? "," : "") << x.item;
                        if (x.cost)
                            cout << "@" << x.cost << (stock->currency == C::medals ? "medals" : "coins");
                    }
                }
            }
            for (auto &r : owners) {
                cout << " entry=" << r.pc << "/";
                if (r.object)
                    cout << "object" << *r.object;
                else
                    cout << "scene";
                cout << "/" << r.channel;
            }
            cout << "\n";
        }
    }
};

std::string_view sceneName(string_view path) {
    if (!path.starts_with("DATA/MAP/") && !path.starts_with("DATA/FIELD/"))
        return {};
    auto name = path.substr(path.find_last_of('/') + 1);
    constexpr string_view suffix = ".chaindata.lz";
    if (!name.ends_with(suffix))
        return {};
    name.remove_suffix(suffix.size());
    auto pos = name.rfind('_');
    if (pos != name.npos &&
        (name.substr(pos) == "_blk" || name.find_first_not_of("0123456789", pos + 1) == name.npos))
        return {};
    if (name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") !=
        name.npos)
        throw runtime_error("Unexpected scene key");
    return name;
}
int credits(Disc &disc, const Query &q, string_view language) {
    struct Credit {
        std::string_view map;
        unsigned message, page;
        std::string label;
        SpeakerHeader::Token token;
    };
    Voices lexicon(language);
    std::vector<Credit> pages;
    size_t unmarked = 0, anonymous = 0, unidentified = 0, notices = 0, inferred = 0;
    for (auto &[key, extent] : disc.members()) {
        auto map = sceneName(key);
        if (map.empty())
            continue;
        if (extent.size > 32 * 1024 * 1024)
            throw runtime_error("Oversized scene archive");
        auto data = bianca::local::inflate(disc.load(extent));
        bianca::local::messages(data, (language == "en" || language == "es" || language == "it"), [&](unsigned id, unsigned page, string_view text) {
            if (page == 0)
                lexicon.learn(map, id, text);
            if (!q.map.empty() && map != q.map)
                return;
            auto label = SpeakerHeader::read(text, language, map, {Source::scenario, id, page});
            inferred += label.inferred;
            if (label.notice)
                ++notices;
            else if (label.anonymous)
                ++anonymous;
            else if (label.tag.empty())
                ++unmarked;
            else
                pages.push_back({map, id, page, std::string(label.label), label.token});
        });
    }
    std::map<string_view, size_t> counts;
    for (auto &p : pages) {
        SpeakerHeader header{};
        header.label = p.label;
        header.token = p.token;
        auto name = lexicon.lookup(header);
        if (name.empty()) {
            ++unidentified;
            continue;
        }
        ++counts[name];
        if (q.kind == "--speaker" && name == q.conditionName)
            cout << p.map << " message=" << p.message << " page=" << p.page << " speaker=" << name << "\n";
    }
    if (q.kind == "--speaker")
        return counts.contains(q.conditionName) ? 0 : 2;
    for (auto [name, n] : counts)
        cout << "speaker=" << name << " pages=" << n << "\n";
    cout << "pages=" << pages.size() + unmarked + anonymous + notices << " notices=" << notices
         << " inferred=" << inferred << " credited=" << pages.size() - unidentified
         << " anonymous=" << anonymous << " unmarked=" << unmarked << " unresolved=" << unidentified << "\n";
    return counts.empty() && unmarked + anonymous + unidentified + notices == 0 ? 2 : 0;
}
} // namespace
int main(int argc, char **argv) try {
    Query q(argc, argv);
    Disc disc(argv[2]);
    auto image = disc.load(disc.find("SLPM_655.55"));
    auto digest = sha256(image);
    string_view language;
#define EDITION(lang, title, disc, elf, sector, size)                                                        \
    if (digest == elf)                                                                                       \
        language = lang;
#include "editions.inc"
#undef EDITION
    if (language.empty())
        throw runtime_error("Unknown executable. Use a verified source image.");
    if (q.kind == "--speakers" || q.kind == "--speaker")
        return credits(disc, q, language);
    if ((q.kind == "--seller" || q.kind == "--services" || q.kind == "--service") &&
        !q.merchants.loadImage(image))
        throw runtime_error("Invalid shop table");
    q.prepare(disc);
    if (q.kind == "--skill" || q.kind == "--article")
        return 0;
    Report report;
    for (auto &[key, extent] : disc.members()) {
        auto name = sceneName(key);
        if (name.empty() || (!q.map.empty() && q.map != name))
            continue;
        if (extent.size > 32 * 1024 * 1024)
            throw runtime_error("Oversized scene archive");
        auto data = bianca::local::inflate(disc.load(extent));
        auto script = bianca::local::member(data, "ACST");
        if (script.empty())
            continue;
        bianca::Program p;
        if (!p.load(script))
            throw runtime_error("Unsupported event program in " + std::string(name));
        if (q.kind == "--audit")
            report.audit(p, q, data, language);
        report.scene(name, p, q);
    }
    if (!report.scenes)
        throw runtime_error("No matching scene program");
    if (q.kind == "--cast")
        for (auto &[role, n] : report.roles)
            cout << "role=" << role << " residents=" << n << "\n";
    if (q.kind == "--milestone" || q.kind == "--progress")
        report.printProgress(disc, q);
    if (q.kind == "--conditions")
        report.printConditions();
    if (q.kind == "--coverage")
        report.printCoverage();
    if (q.kind == "--audit") {
        report.printCoverage();
        cout << "pages=" << report.pages << " destinations=" << report.targets
             << " unregistered=" << report.unboundReactions << " referenced-battles=" << report.starts.size()
             << "\n";
        if (!report.gaps.empty())
            return 2;
    } else
        report.printBattles(q);
    std::cerr << "program=" << language << " scenes=" << report.scenes << " objects=" << report.objects
              << " entries=" << report.entries << " opcodes=" << report.forms.size()
              << " flags=" << report.flags << " messages=" << report.messages << " offers=" << report.offers
              << " reactions=" << report.responses << " matches=" << report.matches << "\n";
    return q.kind.empty() || report.matches ? 0 : 2;
} catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
}
