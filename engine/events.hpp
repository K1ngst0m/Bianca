#pragma once
#include "stage.hpp"
#include "travel.hpp"
#include "routines.hpp"
#include "wild.hpp"
#include "screen.hpp"
#include <variant>

namespace bianca {
struct ScriptControl {
    enum class Kind { end, delay, jump, call, resume };
    Kind kind;
    unsigned ticks{};
    static std::optional<ScriptControl> read(const Instruction &i) {
        switch (i.opcode) {
        case 0:
            return ScriptControl{Kind::end};
        case 1:
            return ScriptControl{Kind::delay, i.operands[0]};
        case 4:
            return ScriptControl{Kind::jump};
        case 5:
            return ScriptControl{Kind::call};
        case 8:
            return ScriptControl{Kind::resume};
        default:
            return {};
        }
    }
};
struct ResourceEvent {
    enum class Kind { cache, flush, ignoredHint };
    Kind kind;
    std::string resource;
    unsigned hint{};
    static std::optional<ResourceEvent> read(const Instruction &i) {
        if (i.opcode == 177)
            return ResourceEvent{Kind::ignoredHint, {}, i.operands[0] & 4095};
        if (i.opcode != 409 || i.literal.empty())
            return {};
        if (i.literal == "CACHEFREE")
            return ResourceEvent{Kind::flush, {}};
        return ResourceEvent{Kind::cache, i.literal};
    }
};
struct FieldCommand {
    enum class Kind {
        clock,
        menuPage,
        alternateCamera,
        blend,
        resetTravel,
        runThroughYield,
        exhibit,
        appraiseMuseum,
        credits,
        trainAndRestore,
        layer,
        worldPace,
        relativeFollowers,
        grantWagon,
        seekTransport,
        routeBit,
        fieldHold,
        gravity,
        resetGravity,
        resetFormation,
        partySpace,
        returnFollowers,
        mapVariant
    };
    Kind kind;
    unsigned value{}, ticks{};
    bool enabled{};
    float acceleration{};
    std::optional<FieldTuning::Return> followers(std::array<float, 3> origin, unsigned count) const {
        if (kind != Kind::returnFollowers || count < 2 || count > 16 ||
            !std::all_of(origin.begin(), origin.end(), [](float x) { return std::isfinite(x); }))
            return {};
        return FieldTuning::Return{origin, .2f, 12.f, 0.f, .1f, uint16_t((1u << count) - 2), 0};
    }
    // Route and field holds touch single bits in separate control words.
    std::optional<unsigned> applyControl(unsigned bits) const {
        auto mask = kind == Kind::routeBit ? 1u : kind == Kind::fieldHold ? 16u : 0u;
        if (!mask)
            return {};
        return value ? bits | mask : bits & ~mask;
    }
    std::optional<std::string> variantKey(std::string key) const {
        if (kind != Kind::mapVariant || value > 3 || key.empty() || key.back() < '0' || key.back() > '9')
            return {};
        key.back() = char('0' + value);
        return key;
    }
    std::string_view name() const {
        constexpr std::string_view names[]{"clock",
                                           "menu-page",
                                           "alternate-camera",
                                           "screen-blend",
                                           "reset-travel",
                                           "run-through-yield",
                                           "exhibit",
                                           "appraise-museum",
                                           "credits",
                                           "train-and-restore",
                                           "layer",
                                           "world-pace",
                                           "relative-followers",
                                           "grant-wagon",
                                           "seek-transport",
                                           "route-bit",
                                           "field-hold",
                                           "gravity",
                                           "reset-gravity",
                                           "reset-formation",
                                           "party-space",
                                           "return-followers",
                                           "map-variant"};
        return unsigned(kind) < std::size(names) ? names[unsigned(kind)] : std::string_view{};
    }
    static std::optional<FieldCommand> read(const Instruction &i) {
        using K = Kind;
        auto &v = i.operands;
        switch (i.opcode) {
        case 283:
            if (v[0] == 9)
                return FieldCommand{K::blend};
            return {};
        case 129:
            return FieldCommand{K::worldPace};
        case 264:
            return FieldCommand{K::relativeFollowers, v[0] & 1};
        case 266:
            return FieldCommand{K::grantWagon, 1};
        case 267:
            return FieldCommand{K::seekTransport, 20};
        case 268:
            return FieldCommand{K::routeBit, unsigned(v[0] == 1)};
        case 269:
            return FieldCommand{K::fieldHold, unsigned(!v[0])};
        case 326:
        case 327: {
            auto x = i.opcode == 326 ? i.scalar(0) : std::optional<float>{.6f};
            if (!x)
                return {};
            return FieldCommand{i.opcode == 326 ? K::gravity : K::resetGravity, 0, 0, false,
                                std::clamp(*x, 0.f, .6f)};
        }
        case 335:
            return FieldCommand{K::resetFormation, 23};
        case 365:
            return FieldCommand{K::partySpace, v[0] & 255};
        case 402:
            return FieldCommand{K::returnFollowers};
        case 413:
            return FieldCommand{K::mapVariant, v[0] == 1 ? 0u : v[0] == 2 ? 3u : v[0] == 3 ? 1u : 2u};
        case 145:
            return FieldCommand{K::clock, v[0] & 255};
        case 187:
            return FieldCommand{K::menuPage, (v[0] & 255) % 9};
        case 376:
            return FieldCommand{K::alternateCamera, unsigned(v[0] == 1)};
        case 353:
            return FieldCommand{K::blend, v[0], v[1]};
        case 361:
            return FieldCommand{K::resetTravel};
        case 352:
            return FieldCommand{K::runThroughYield, unsigned(v[0] != 0)};
        case 374:
        case 388:
            return FieldCommand{K::exhibit, unsigned(i.opcode == 388)};
        case 305:
            return FieldCommand{K::appraiseMuseum};
        case 393:
            return FieldCommand{K::credits, v[0]};
        case 255:
            return FieldCommand{K::trainAndRestore, 0x614a51};
        case 332:
            return FieldCommand{K::layer, v[0], 0, v[1] != 0};
        default:
            return {};
        }
    }
};
struct BattleRequest {
    unsigned id;
};
struct ScriptVariables {
    std::array<Variable, 3> slots{};
    unsigned count{};
};
// Dispatch by effect. The source instruction still owns control flow,
// branch targets and any additional test (including conditional calls).
using FieldEvent =
    std::variant<std::monostate, FocusEffect, ScriptControl, FieldCommand, ReactionEvent, ResourceEvent,
                 ScriptFlag, ScriptVariables, ObjectEvent, BattleRequest, ItemEvent, Recovery, GoldEvent,
                 RosterEvent, SoundEvent, EffectEvent, Treasure, ItemDisplay, ScreenChange, FormationEvent,
                 Award, VisualEvent, EncounterSwitch, BoundaryEvent, DoorEvent, Direction, TravelEvent,
                 CameraEvent, DialogueEvent, Routine, Condition, ModelCue, AmbientCue>;
inline FieldEvent fieldEvent(const Instruction &i) {
    if (auto e = AmbientCue::read(i))
        return *e;
    if (auto e = ModelCue::read(i))
        return *e;
    if (auto e = ItemDisplay::read(i))
        return *e;
    if (auto e = FocusEffect::read(i))
        return *e;
    if (auto e = i.flag())
        return *e;
    if (auto e = i.objectEvent())
        return *e;
    if (auto e = i.variable()) {
        ScriptVariables v;
        v.slots[v.count++] = *e;
        if (i.opcode == 389)
            for (unsigned j = 1; j < 3; ++j) {
                auto slot = i.variable(j);
                if (!slot)
                    return {};
                v.slots[v.count++] = *slot;
            }
        return v;
    }
    if (auto e = i.battle())
        return BattleRequest{*e};
    if (auto e = FieldCommand::read(i))
        return *e;
    if (auto e = ScriptControl::read(i))
        return *e;
    if (auto e = ReactionEvent::read(i))
        return *e;
    if (auto e = ResourceEvent::read(i))
        return *e;
    if (auto e = ItemEvent::read(i))
        return *e;
    if (auto e = Recovery::read(i))
        return *e;
    if (auto e = GoldEvent::read(i))
        return *e;
    if (auto e = RosterEvent::read(i))
        return *e;
    if (auto e = SoundEvent::read(i))
        return *e;
    if (auto e = EffectEvent::read(i))
        return *e;
    if (auto e = Treasure::read(i))
        return *e;
    if (auto e = ScreenChange::read(i))
        return *e;
    if (auto e = FormationEvent::read(i))
        return *e;
    if (auto e = Award::read(i))
        return *e;
    if (auto e = VisualEvent::read(i))
        return *e;
    if (auto e = EncounterSwitch::read(i))
        return *e;
    if (auto e = BoundaryEvent::read(i))
        return *e;
    if (auto e = DoorEvent::read(i))
        return *e;
    if (auto e = Direction::read(i))
        return *e;
    if (auto e = TravelEvent::read(i))
        return *e;
    if (auto e = CameraEvent::read(i))
        return *e;
    if (auto e = DialogueEvent::read(i))
        return *e;
    if (auto e = Routine::read(i))
        return *e;
    if (auto condition = i.predicate())
        return condition;
    return {};
}
inline bool classified(const Instruction &i) {
    return !std::holds_alternative<std::monostate>(fieldEvent(i));
}
// One instruction can configure future work or touch several independent
// flags. Keep these roles out of branch evaluation. Registering a chest,
// for example, does not set its claim bit when the script runs.
struct FlagLink {
    enum class Role { direct, routine, lineup, claim, lock, requestTrack, waitTrack, releaseTrack, chime };
    Role role;
    ScriptFlag flag;
    std::string_view name() const {
        constexpr std::string_view names[]{"direct",        "routine",    "lineup",        "claim", "lock",
                                           "track-request", "track-wait", "track-release", "chime"};
        return unsigned(role) < std::size(names) ? names[unsigned(role)] : std::string_view{};
    }
};
struct FlagLinks {
  private:
    std::array<FlagLink, 3> links{};
    unsigned count{};

  public:
    auto entries() const & { return std::span(links).first(count); }
    void entries() const && = delete;
    bool references(unsigned bank, unsigned bit) const {
        for (auto &e : entries())
            if (e.flag.bank == bank && e.flag.bit == bit)
                return true;
        return false;
    }
    static FlagLinks read(const Instruction &i, const TrackState *playback = nullptr) {
        using R = FlagLink::Role;
        using A = FlagAccess;
        FlagLinks out;
        auto add = [&](R r, ScriptFlag f) { out.links[out.count++] = {r, f}; };
        if (auto f = i.flag())
            add(R::direct, *f);
        else if (auto r = Routine::read(i)) {
            for (auto w : r->writes())
                add(R::routine, w);
            if (r->kind == Routine::Kind::familyLineup)
                add(R::lineup, {0, 206, A::testSet});
        } else if (auto t = Treasure::read(i)) {
            add(R::claim, {0, t->claimed.bit, A::set});
            if (t->requiresFlag)
                add(R::lock, {0, t->requiresFlag->bit, A::testSet});
        } else if (auto e = ItemDisplay::read(i); e && e->chime)
            add(R::chime, {0, 859, A::testClear});
        else if (i.opcode == 315 || i.opcode == 317 || i.opcode == 318) {
            auto sound = *SoundEvent::read(i);
            // All four stock channel tables are identity maps. A live
            // table takes priority, including an unavailable channel.
            if (sound.selector >= 51)
                return out;
            auto track = playback ? playback->resolve(sound) : std::optional<unsigned>{sound.selector};
            if (!track || *track >= 10240 - 9500)
                return out;
            if (i.opcode != 318)
                add(R::requestTrack, {0, 9500 + *track, A::set});
            else {
                add(R::waitTrack, {0, 9500 + *track, A::testClear});
                add(R::releaseTrack, {0, 9500 + *track, A::clear});
            }
        }
        return out;
    }
};
} // namespace bianca
