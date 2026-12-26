#pragma once
#include "reactions.hpp"
#include "services.hpp"
#include "camera.hpp"
#include "signals.hpp"
#include "appearance.hpp"
#include "landmarks.hpp"
#include "supplies.hpp"
#include "treasure.hpp"
#include "field_math.hpp"
#include <cmath>

namespace bianca {
struct Fiber {
    enum class Kind { scene, common, interaction, object };
    Kind kind;
    unsigned index, entry, pc, wait;
    std::array<unsigned, 11> stack{};
    unsigned depth;
    bool ignoreYield{};
    std::span<const unsigned> returns() const { return {stack.data(), depth}; }
};
// The resident uses a second path controller, distinct from the actor's
// list of walk destinations. Even when they share a model, two residents
// do not share a phase. A prepared path may be dormant.
struct ResidentMotion {
    FieldCurve path;
    unsigned duration{}, counter{}, physics{};
    bool fixedFacing{}, looping{}, running{}, ready{};
    float verticalVelocity{};
    bool followsLeader{};
    struct Bob {
        float amplitude, radiansPerTick, phase;
    };
    std::optional<Bob> bob;
    std::optional<std::array<float, 2>> groundReference{};
    std::optional<FieldCurve::Point> next() const {
        if (!running || !duration || counter > duration)
            return {};
        return path.at(float(counter) * (1.f / float(duration)));
    }
};
struct ScriptBinding {
    bool enabled{};
    // Only for reproducing the VM's selector comparison. The rendering
    // registry and logical object lifetime can disagree during a transition.
    std::optional<int> dispatchSlot;
    std::optional<bool> residentReady;
    std::optional<bool> residentThroughObstacle{}, propThroughObstacle{};
    // An enabled object can have no actor. A reused model is not an identity.
    std::vector<unsigned> actors;
    std::optional<ResidentMotion> motion{};
    std::optional<PropAccess> prop{};
    std::optional<unsigned> actor() const {
        if (actors.size() == 1)
            return actors.front();
        return {};
    }
};

// Script bounds are packed as low X, high Y, high Z, high X, low Y,
// low Z. Both faces belong to the volume. Use the native trigger point,
// which can follow a vehicle rather than a roster member.
struct TriggerBox {
    std::array<float, 3> low{}, high{};
    bool inverted{};
    static std::optional<TriggerBox> read(const Instruction &step) {
        const unsigned first = step.opcode == 175 ? 1 : 0;
        if (!first && step.opcode != 74 && step.opcode != 250)
            return {};
        TriggerBox b;
        b.inverted = step.opcode == 250;
        for (unsigned j = 0; j < 3; ++j) {
            auto lo = step.scalar(first + (j ? j + 3 : j)), hi = step.scalar(first + (j ? j : j + 3));
            if (!lo || !hi || !std::isfinite(*lo) || !std::isfinite(*hi) || *lo > *hi)
                return {};
            b.low[j] = *lo;
            b.high[j] = *hi;
        }
        return b;
    }
    bool contains(const std::array<float, 3> &position) const {
        for (unsigned j = 0; j < 3; ++j)
            if (!(position[j] >= low[j] && position[j] <= high[j]))
                return false;
        return true;
    }
};

// Simulation state, sampled independently of the displayed projection.
// The field VM uses filtered input. It can ignore a held pad while the
// player is locked or consume a direction from either analog channel.
struct FieldInput {
    uint16_t held{};
    bool stick{}, direction{}, enabled{};
    uint16_t pressed{}, released{};
    std::optional<bool> wait(unsigned key, unsigned mode) const {
        if (mode > 2)
            return {};
        auto input = *this;
        if (mode)
            input.held = mode == 1 ? pressed : released;
        return input.test(key);
    }
    std::optional<bool> test(unsigned key) const {
        constexpr uint16_t masks[]{0xfff0, 8192, 32768, 16384, 4096, 1280, 2560, 2,   4,
                                   1024,   2048, 256,   512,   8,    1,    0,    240, 240};
        if (key >= std::size(masks))
            return {};
        return enabled && ((held & masks[key]) || (key == 15 && stick) || ((!key || key >= 16) && direction));
    }
};

struct FieldConditions {
    std::optional<FieldInput> input;
    std::optional<unsigned> travelMode;
    std::optional<bool> worldByteClear;
    unsigned cameraMode{};
    bool travelOverride{};
    // Retain the original field name for source compatibility with older clients.
    bool transitionClear() const { return battleIdle; }
    bool messageReady{}, battleIdle{}, battleStartReady{}, souvenirMenuClosed{}, sceneSync{};
    std::optional<bool> windowsClosed, travelReady, offsetZero;
    std::array<std::optional<bool>, 64> trackReady{};
    std::optional<bool> test(const Instruction &step) const {
        auto arg = step.operands[0];
        switch (step.opcode) {
        case 23:
        case 24:
            return input ? input->test(arg) : std::nullopt;
        case 35:
            return messageReady;
        case 77:
        case 93:
            return worldByteClear;
        case 136:
            return battleIdle;
        case 149:
            return battleStartReady;
        case 299:
            return windowsClosed;
        case 318:
            if (arg < trackReady.size())
                return trackReady[arg];
            return {};
        case 346:
            return input ? input->wait(arg, step.operands[1]) : std::nullopt;
        case 362:
            return travelReady;
        case 375:
        case 389:
            return souvenirMenuClosed;
        case 403:
            return offsetZero;
        case 420:
            return sceneSync;
        case 117:
        case 104:
        case 105:
            return cameraMode < 2 || cameraMode > 4;
        case 217:
            if (travelMode)
                return *travelMode == 7;
            break;
        case 304:
            if (arg != 0 && arg != 2 && arg != 7 && (arg < 20 || arg > 23))
                return false;
            if (travelMode)
                return *travelMode == arg;
            break;
        case 367:
            if (travelOverride)
                return true;
            if (travelMode)
                return *travelMode == 22 || *travelMode == 29;
            break;
        }
        return {};
    }
};
struct DoorEvent {
    enum class Kind {
        testClosed,
        testOpen,
        openAt,
        openAtPlayer,
        reset,
        block,
        unblock,
        setOpen,
        setClosed,
        closeAt
    };
    Kind kind;
    std::optional<std::array<float, 3>> point{};
    static std::optional<DoorEvent> read(const Instruction &i) {
        using K = Kind;
        DoorEvent d{K::openAt};
        switch (i.opcode) {
        case 125:
            d.kind = K::testClosed;
            break;
        case 126:
            d.kind = K::testOpen;
            break;
        case 128:
            d.kind = K::setOpen;
            break;
        case 296:
            d.kind = K::closeAt;
            break;
        case 297:
            d.kind = K::setClosed;
            break;
        case 137:
            break;
        case 138:
            return DoorEvent{K::reset};
        case 199:
            return DoorEvent{K::openAtPlayer};
        case 276:
            d.kind = i.operands[3] ? K::block : K::unblock;
            break;
        default:
            return {};
        }
        return at(i, d.kind);
    }
    static std::optional<DoorEvent> at(const Instruction &i, Kind kind) {
        DoorEvent d{kind};
        auto &p = d.point.emplace();
        for (unsigned axis = 0; axis < 3; ++axis) {
            auto v = i.scalar(axis);
            if (!v || !std::isfinite(*v))
                return {};
            p[axis] = *v;
        }
        return d;
    }
};
// Door searches scan the registered props, including unbound objects.
// Row, script object key and area-relative open bit are distinct IDs.
struct SearchPoint {
    std::array<float, 3> position;
    unsigned bit;
    unsigned row{}, object{}, type{};
    bool active{}, blocked{};
    std::optional<bool> opening{}, closing{};
    std::optional<bool> open(const Story &s) const {
        if (bit >= 512)
            return false;
        return s.bit(6, bit, s.active);
    }
    std::optional<bool> nearby(const DoorEvent &event, std::string_view map,
                               std::optional<std::array<float, 3>> player = {}) const {
        using K = DoorEvent::Kind;
        auto center = event.kind == K::openAtPlayer ? player : event.point;
        if (!center)
            return {};
        float d2 = 0;
        for (unsigned j = 0; j < 3; ++j) {
            if (!std::isfinite((*center)[j]) || !std::isfinite(position[j]))
                return {};
            float delta = detail::fieldAdd((*center)[j], -position[j]);
            if (std::abs(delta) > 100.f)
                return false;
            d2 = detail::fieldAdd(d2, detail::fieldRound(double(delta) * delta));
        }
        if (event.kind == K::setOpen || event.kind == K::setClosed)
            return d2 < 400.f;
        // Only the opening pass extends the search on this map.
        bool search = event.kind == K::openAt || event.kind == K::openAtPlayer;
        return d2 < (search && map == "cfout" ? 10000.f : 625.f);
    }
    std::optional<bool> within(const Instruction &i, const Story &s) const {
        auto event = DoorEvent::at(i, DoorEvent::Kind::testOpen);
        if (!event)
            return {};
        auto close = nearby(*event, {});
        if (!close || !*close)
            return close;
        return open(s);
    }
};
struct FieldTuning {
    // Requests may survive until the field controller can accept them.
    bool relativeFollowers{}, seekTransport{}, resetFormation{}, fieldHold{};
    std::optional<bool> routeBit;
    std::optional<float> gravity;
    struct Return {
        std::array<float, 3> origin;
        float opacityStep, radius, offsetTarget, offsetStep;
        uint16_t approaching, appearing;
    };
    std::optional<Return> followers;
};
struct Scripts {
    Stamp stamp;
    std::vector<Fiber> running;
    std::vector<ScriptBinding> bindings;
    struct Guest {
        unsigned record, model;
    };
    std::array<std::optional<Guest>, 3> guests{};
    // What the current setup would spawn. For the model already on stage
    // use the actor binding from this same observation.
    std::optional<Resident> resident(unsigned object) const {
        auto rows = program().objects();
        if (!stamp.generation || object >= rows.size())
            return {};
        auto result = Resident::read(rows[object]);
        if (result && result->guest) {
            auto &g = guests[*result->guest];
            if (g) {
                result->record = g->record;
                result->model = g->model;
            }
        }
        return result;
    }
    std::array<int32_t, 64> variables{};
    std::vector<uint32_t> queue;
    QueuedDialogue dialogue;
    std::optional<std::vector<DialogueRequest>> requests() const {
        if (!stamp.generation)
            return {};
        return dialogue.parse(queue);
    }
    int16_t selector{};
    std::optional<Clock::Phase> phase;
    uint8_t reply{};
    FieldTuning tuning;
    bool ticking{}, clockRunning{}, alternateCamera{};
    struct Blend {
        bool applying;
        unsigned duration;
        float delta, level;
    };
    std::optional<Blend> screenBlend;
    std::optional<unsigned> souvenirMode;
    std::optional<unsigned> creditsSection;
    std::optional<std::array<float, 3>> triggerPoint;
    std::optional<FieldCamera> camera;
    FieldConditions conditions;
    Landmarks landmarks;
    TrackState music;
    Atmosphere atmosphere;
    bool interludeMarked{};
    std::optional<FocusTween> focusTween;
    std::vector<EffectPath> effects;
    std::vector<FieldMarker> markers;
    std::vector<Emitter> emitters;
    std::array<std::optional<bool>, 64> cueReady{};
    std::vector<SearchPoint> searchPoints;

    std::optional<Conversation> conversation;
    const Reactions &reactions() const { return reactions_; }
    // Run only the party registration entry on copies. Stop on unknown
    // input or side effects rather than treating a missed test as false.
    std::optional<TopicRefresh> refreshTopics(const Story &story, const Supplies &team) const {
        if (!stamp.generation || story.stamp != stamp || team.stamp != stamp || !conversation ||
            conversation->stamp != stamp)
            return {};
        TopicRefresh pass;
        pass.offers = *conversation;
        auto entry = reactions().refresh();
        if (!pass.offers.beginRefresh() || !entry)
            return pass;
        Story flags = story;
        std::vector<unsigned> stack;
        unsigned pc = *entry;
        // Native registrations are short and acyclic. Bound both resources
        // even when a local replacement program contains a loop.
        for (unsigned budget = 4096; budget; --budget) {
            auto *i = program().at(pc);
            if (!i)
                return {};
            pc = i->next;
            if (auto event = ReactionEvent::read(*i); event && event->kind != ReactionEvent::Kind::match) {
                auto result = pass.offers.apply(*event, team);
                if (result == Conversation::Result::unavailable)
                    return {};
                pass.attempts.push_back({i->pc, *event, result});
                continue;
            }
            if (auto flag = i->flag(); flag && flag->writes()) {
                if (!flag->apply(flags))
                    return {};
                pass.writes.push_back(*flag);
                continue;
            }
            if (i->predicate()) {
                auto matched = test(i->pc, flags, &team);
                if (!matched)
                    return {};
                pass.guards.push_back({i->pc, *matched});
                if (!*matched)
                    continue;
            }
            switch (i->flow) {
            case Flow::stop:
            case Flow::stopIf:
                return pass;
            case Flow::resume:
            case Flow::resumeIf:
                if (stack.empty())
                    return {};
                pc = stack.back();
                stack.pop_back();
                break;
            case Flow::call:
            case Flow::callIf:
                if (stack.size() >= 16)
                    return {};
                stack.push_back(pc);
                [[fallthrough]];
            case Flow::jump:
            case Flow::branch:
                if (!i->target)
                    return {};
                pc = *i->target;
                break;
            default:
                return {};
            }
        }
        return {};
    }

    const Reaction *selectedReaction() const {
        auto entry = reactions_.dispatch();
        if (!stamp.generation || !entry || selector < 0)
            return nullptr;
        for (auto &f : running) {
            if (f.kind != Fiber::Kind::common || f.entry != *entry)
                continue;
            auto *item = reactions_.find(unsigned(selector));
            return item && item->target ? item : nullptr;
        }
        return nullptr;
    }
    const Program &program() const { return program_; }
    const ScriptBinding *binding(unsigned index) const {
        return index < bindings.size() ? &bindings[index] : nullptr;
    }
    std::optional<unsigned> objectForActor(unsigned id) const {
        std::optional<unsigned> result;
        for (unsigned i = 0; i < bindings.size(); ++i) {
            const auto &ids = bindings[i].actors;
            if (std::find(ids.begin(), ids.end(), id) == ids.end())
                continue;
            if (result)
                return {};
            result = i;
        }
        return result;
    }
    // The owner of a running entry remains the same across a nested call.
    // A dialogue may itself refer to another character or narrator.
    std::optional<unsigned> interaction() const {
        std::optional<unsigned> result;
        for (const auto &f : running) {
            if (f.kind != Fiber::Kind::interaction)
                continue;
            auto *e = program_.entry(f.entry);
            if (!e || !e->object || result)
                return {};
            result = e->object;
        }
        return result;
    }
    // Evaluate one guard at the sampled latch. This never runs a script
    // forward. Other fibers may change the condition before it executes.
    std::optional<bool> test(unsigned pc, const Story &s, const Supplies *items = nullptr) const {
        if (!stamp.generation || s.stamp != stamp)
            return {};
        auto *step = program_.at(pc);
        if (!step)
            return {};
        if (step->predicate().source == Condition::Source::supplies) {
            if (items && items->stamp == stamp)
                return items->test(*step);
            return {};
        }
        if (auto flag = step->flag())
            return flag->matches(s);
        auto &v = step->operands;
        switch (step->opcode) {
        case 64:
            if (auto b = binding(v[0]))
                return b->residentReady;
            return {};
        case 27:
        case 28: {
            auto e = step->objectEvent();
            auto *b = e ? binding(e->object) : nullptr;
            if (!b)
                return {};
            return b->enabled == e->enabled();
        }
        case 74:
        case 250:
            if (auto b = TriggerBox::read(*step); b && triggerPoint)
                return b->contains(*triggerPoint) != b->inverted;
            return {};
        case 207:
            if (v[0] < cueReady.size())
                return cueReady[v[0]];
            return {};
        case 251:
        case 274:
        case 298:
            return landmarks.test(*step);
        case 125:
        case 126: {
            bool unknown = false;
            for (auto &p : searchPoints) {
                auto found = p.within(*step, s);
                if (!found)
                    unknown = true;
                else if (*found)
                    return step->opcode == 126;
            }
            if (unknown)
                return {};
            return step->opcode == 125;
        }
        case 113:
            return camera ? std::optional(!camera->movingFocus) : std::nullopt;
        case 115:
            return camera ? std::optional(!camera->movingEye) : std::nullopt;
        case 34:
            if (reply == 1 || reply == 2)
                return reply == 1;
            return {};
        case 226: {
            if (auto reg = step->variable())
                return reg->test(variables[reg->index]);
            return {};
        }
        case 123:
        case 124: {
            constexpr Clock::Phase phases[]{Clock::Phase::dawn, Clock::Phase::day, Clock::Phase::dusk,
                                            Clock::Phase::night};
            if (!phase || v[0] >= 4)
                return {};
            return (*phase == phases[v[0]]) == (step->opcode == 123);
        }
        case 235:
            return int(v[0] & 4095) == selector;
        default:
            return conditions.test(*step);
        }
    }

  private:
    friend struct detail::ScriptReader;
    Program program_;
    Reactions reactions_;
    std::vector<uint8_t> image;
    unsigned relocation{};
    std::vector<unsigned> cues, tracks;
};
} // namespace bianca
