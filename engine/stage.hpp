#pragma once
#include "field.hpp"
#include "field_math.hpp"
#include "scripts.hpp"

namespace bianca {
struct Direction {
    enum class Kind {
        move,
        face,
        height,
        waitForMotion,
        faceActor,
        animation,
        opacity,
        waitForPrimary,
        waitForAnimation,
        beginPath,
        startPath,
        fixFacing,
        releaseFacing,
        loopPath,
        unloopPath,
        clearReference,
        stop,
        releaseRotation,
        waitForGround,
        releaseAnimation,
        stopWatching,
        clearTilt,
        manualLook,
        releaseLook,
        waitForFade,
        pathPoint,
        pathDuration,
        groundMode,
        groundReference,
        rotate,
        verticalVelocity,
        spin,
        watch,
        tilt,
        roll,
        lookAngles,
        axisMask,
        fade,
        contact,
        animationGate,
        groundProjection,
        residentThroughObstacle,
        propThroughObstacle,
        enqueuePose,
        animationSteps,
        interruptMotion,
        modelEffect,
        modelChannel,
        turnRate,
        turnTiming,
        followLeader,
        releaseLeader,
        bodyMode,
        propMode,
        preserveHeading,
        linkActor,
        forwardMotion,
        bob,
        resumeMotion,
        modelTurn,
        playbackRate,
        launch,
        vectorMotion
    };
    std::string_view name() const {
        constexpr std::string_view names[]{"move",
                                           "face",
                                           "height",
                                           "wait-for-motion",
                                           "face-actor",
                                           "animation",
                                           "opacity",
                                           "wait-for-primary",
                                           "wait-for-animation",
                                           "begin-path",
                                           "start-path",
                                           "fix-facing",
                                           "release-facing",
                                           "loop-path",
                                           "unloop-path",
                                           "clear-reference",
                                           "stop",
                                           "release-rotation",
                                           "wait-for-ground",
                                           "release-animation",
                                           "stop-watching",
                                           "clear-tilt",
                                           "manual-look",
                                           "release-look",
                                           "wait-for-fade",
                                           "path-point",
                                           "path-duration",
                                           "ground-mode",
                                           "ground-reference",
                                           "rotate",
                                           "vertical-velocity",
                                           "spin",
                                           "watch",
                                           "tilt",
                                           "roll",
                                           "look-angles",
                                           "axis-mask",
                                           "fade",
                                           "contact",
                                           "animation-gate",
                                           "ground-projection",
                                           "resident-through-obstacle",
                                           "prop-through-obstacle",
                                           "enqueue-pose",
                                           "animation-steps",
                                           "interrupt-motion",
                                           "model-effect",
                                           "model-channel",
                                           "turn-rate",
                                           "turn-timing",
                                           "follow-leader",
                                           "release-leader",
                                           "body-mode",
                                           "prop-mode",
                                           "preserve-heading",
                                           "link-actor",
                                           "forward-motion",
                                           "bob",
                                           "resume-motion",
                                           "model-turn",
                                           "playback-rate",
                                           "launch",
                                           "vector-motion"};
        auto index = unsigned(kind);
        return index < std::size(names) ? names[index] : std::string_view{};
    }
    Kind kind;
    Subject subject;
    std::optional<Subject> other;
    std::array<float, 3> xyz{};
    float value{};
    uint16_t variant{}, mode{}, argument{};
    int duration{};
    unsigned axes{7};
    std::array<float, 3> secondary{};
    std::array<float, 3> destination(std::array<float, 3> from) const {
        for (unsigned k = 0; k < 3; ++k)
            if (axes & (1u << k))
                from[k] = xyz[k];
        return from;
    }
    static float radians(float degrees) {
        const float scaled = detail::fieldRound(double(degrees) * 3.14159265358979323846f);
        return detail::fieldRound(double(scaled) * (1.f / 180.f));
    }
    std::optional<float> radiansPerTick() const {
        if (kind == Kind::bob)
            return radians(xyz[1]);
        if (kind == Kind::turnRate)
            return radians(value);
        if (kind != Kind::spin || !duration)
            return {};
        return (mode == 2 ? -1.f : 1.f) * 6.283185307179586f * float(variant) / float(duration);
    }
    static std::optional<Direction> read(const Instruction &step) {
        auto &v = step.operands;
        Direction result{Kind::move, Subject::decode(uint16_t(v[0])), {}};
        switch (step.opcode) {
        case 360:
            result.kind = v[1] ? Kind::interruptMotion : Kind::resumeMotion;
            break;
        case 329:
        case 334:
        case 370: {
            auto x = step.scalar(1);
            if (!x)
                return {};
            if (step.opcode == 329) {
                result.kind = Kind::modelTurn;
                result.mode = 2;
                result.value = radians(*x);
            } else if (step.opcode == 334) {
                result.kind = Kind::playbackRate;
                result.value = *x;
            } else {
                result.kind = Kind::launch;
                result.value = -(*x == -1 ? 2.f : *x == -2 ? 3.f : *x == -3 ? 5.f : *x);
                result.secondary[1] = .6f;
            }
            break;
        }
        case 404:
            result.kind = Kind::vectorMotion;
            for (unsigned k = 0; k < 3; ++k) {
                auto first = step.scalar(k + 1), second = step.scalar(k + 4);
                if (!first || !second)
                    return {};
                result.xyz[k] = *first;
                result.secondary[k] = *second;
            }
            break;
        case 292: {
            auto mode = v[1] & 255;
            if (mode > 6)
                return {};
            constexpr unsigned masks[]{0, 1, 6, 3, 7};
            result.variant = mode;
            if (mode < 5) {
                result.kind = Kind::bodyMode;
                result.mode = masks[mode];
            } else {
                result.kind = Kind::propMode;
                result.mode = mode - 5;
            }
            break;
        }
        case 302: {
            auto offset = step.scalar(3), distance = step.scalar(4);
            if (!offset || !distance)
                return {};
            result.kind = Kind::linkActor;
            result.other = Subject::decode(uint16_t(v[1]));
            // Only the last two scalar arguments reach the attachment table.
            result.xyz[1] = *offset;
            result.xyz[2] = *distance;
            break;
        }
        case 320:
            result.kind = Kind::forwardMotion;
            break;
        case 407:
            result.kind = Kind::preserveHeading;
            result.mode = v[1] == 0;
            break;
        case 54:
        case 55:
        case 66: {
            result.subject = {Subject::Kind::object, uint16_t(v[0])};
            result.kind = step.opcode == 54 ? Kind::followLeader : Kind::releaseLeader;
            if (step.opcode == 66) {
                auto amplitude = step.scalar(1), rate = step.scalar(2);
                if (!amplitude || !rate)
                    return {};
                result.kind = Kind::bob;
                result.value = *amplitude;
                result.xyz[1] = *rate;
            }
            break;
        }
        case 408:
        case 416: {
            result.kind = Kind::enqueuePose;
            // An explicit field slot counts the wagon and its horse.
            if (step.opcode == 416) {
                if (v[0] >= 9)
                    return {};
                result.subject = {Subject::Kind::fieldSlot, v[0]};
            }
            auto yaw = step.scalar(1);
            if (!yaw)
                return {};
            result.value = *yaw;
            for (unsigned j = 0; j < 3; ++j) {
                auto coord = step.scalar(j + 2);
                if (!coord)
                    return {};
                result.xyz[j] = *coord;
            }
            result.variant = uint16_t(v[5]);
            result.mode = uint16_t(v[6]);
            break;
        }
        case 160:
            result.kind = Kind::animationSteps;
            result.mode = uint8_t(v[1]);
            break;
        case 168:
            result.kind = Kind::interruptMotion;
            break;
        case 186:
            if (v[1] > 4)
                return {};
            result.kind = Kind::modelEffect;
            result.mode = uint16_t(v[1]);
            break;
        case 392:
            result.kind = Kind::modelChannel;
            result.mode = uint8_t(v[1]);
            break;
        case 349: {
            result.kind = Kind::turnRate;
            auto speed = step.scalar(1);
            if (!speed)
                return {};
            result.value = *speed;
            break;
        }
        case 350:
            result.kind = Kind::turnTiming;
            result.duration = int16_t(v[1]);
            break;
        case 158:
        case 159:
            result.kind = Kind::animationGate;
            result.mode = step.opcode == 158;
            break;
        case 181:
            result.kind = Kind::groundProjection;
            result.mode = v[1] != 0;
            break;
        case 354:
        case 355:
            result.kind = step.opcode == 354 ? Kind::residentThroughObstacle : Kind::propThroughObstacle;
            result.subject = {Subject::Kind::object, uint16_t(v[0])};
            result.mode = v[1] != 0;
            break;
        case 41:
        case 44:
        case 45:
        case 63: {
            const bool masked = step.opcode == 63;
            if (masked) {
                constexpr unsigned masks[]{1, 2, 4, 3, 5, 6};
                result.axes = v[0] < std::size(masks) ? masks[v[0]] : 0;
                result.subject = Subject::decode(uint16_t(v[1]));
            }
            if (step.opcode == 41)
                result.kind = Kind::pathPoint;
            for (unsigned i = 0; i < 3; ++i) {
                auto f = step.scalar(i + 1 + masked);
                if (!f)
                    return {};
                result.xyz[i] = *f;
            }
            if (step.opcode == 44 || masked) {
                result.variant = uint16_t(v[4 + masked]);
                result.mode = uint16_t(v[5 + masked]);
            }
            break;
        }
        case 42:
            result.kind = Kind::pathDuration;
            result.duration = std::max(1, int(uint16_t(v[1])));
            break;
        case 52:
            result.kind = Kind::groundMode;
            result.mode = v[1] & 3;
            break;
        case 53:
        case 170:
        case 180: {
            auto a = step.scalar(1), b = step.scalar(2);
            if (!a || !b)
                return {};
            result.kind = step.opcode == 53    ? Kind::groundReference
                          : step.opcode == 170 ? Kind::tilt
                                               : Kind::lookAngles;
            result.xyz = {*a, 0, *b};
            break;
        }
        case 59:
        case 65:
        case 171: {
            auto a = step.scalar(1);
            if (!a)
                return {};
            result.kind = step.opcode == 59   ? Kind::rotate
                          : step.opcode == 65 ? Kind::verticalVelocity
                                              : Kind::roll;
            result.value = *a;
            if (step.opcode == 65)
                result.value = -(*a == -1 ? 2.f : *a == -2 ? 3.f : *a == -3 ? 5.f : *a);
            break;
        }
        case 68:
            result.kind = Kind::spin;
            result.duration = uint16_t(v[1]);
            result.variant = uint16_t(v[2]);
            result.mode = uint8_t(v[3]);
            break;
        case 182:
            result.kind = Kind::axisMask;
            result.mode = uint16_t(v[1]);
            break;
        case 183:
            result.kind = Kind::contact;
            result.mode = v[1] != 0;
            break;
        case 184:
            result.kind = Kind::fade;
            result.value = v[1] == 0 ? 1.f : v[1] == 1 ? .5f : 0.f;
            result.duration = v[2] == 0 ? 15 : v[2] == 1 ? 8 : v[2] == 2 ? 60 : int8_t(v[2]);
            break;
        case 48:
        case 51:
        case 67:
        case 154:
        case 157:
        case 167: {
            auto f = step.scalar(1);
            if (!f)
                return {};
            result.value = *f;
            result.kind = step.opcode == 51 ? Kind::height : step.opcode == 167 ? Kind::opacity : Kind::face;
            if (step.opcode == 67)
                result.mode = uint16_t(v[2]);
            break;
        }
        case 40:
            result.kind = Kind::beginPath;
            break;
        case 43:
            result.kind = Kind::startPath;
            break;
        case 46:
            result.kind = Kind::fixFacing;
            break;
        case 47:
            result.kind = Kind::releaseFacing;
            break;
        case 49:
            result.kind = Kind::loopPath;
            break;
        case 50:
            result.kind = Kind::unloopPath;
            break;
        case 57:
            result.kind = Kind::clearReference;
            break;
        case 58:
            result.kind = Kind::stop;
            break;
        case 60:
            result.kind = Kind::releaseRotation;
            break;
        case 64:
            result.kind = Kind::waitForGround;
            break;
        case 155:
            result.kind = Kind::waitForMotion;
            break;
        case 156:
            result.kind = Kind::waitForPrimary;
            break;
        case 163:
            result.kind = Kind::releaseAnimation;
            break;
        case 165:
            result.kind = Kind::stopWatching;
            break;
        case 166:
            result.kind = Kind::waitForAnimation;
            break;
        case 172:
            result.kind = Kind::clearTilt;
            break;
        case 173:
            result.kind = Kind::manualLook;
            break;
        case 174:
            result.kind = Kind::releaseLook;
            break;
        case 185:
            result.kind = Kind::waitForFade;
            break;
        case 321:
            result.kind = Kind::stop;
            break;
        case 161:
        case 164:
            result.kind = step.opcode == 161 ? Kind::faceActor : Kind::watch;
            result.other = Subject::decode(uint16_t(v[1]));
            break;
        case 333:
            result.argument = uint16_t(v[3]);
            [[fallthrough]];
        case 162:
            result.kind = Kind::animation;
            result.variant = uint16_t(v[1]);
            result.mode = uint16_t(v[2]);
            break;
        default:
            return {};
        }
        return result;
    }
};

struct ActorPlayback {
    unsigned position{}, limit{}, tracks{};
    bool active{};
    bool ready() const { return !active || position >= limit; }
};

struct Choreography {
    std::optional<ActorPlayback> playback;
    unsigned actor{}, model{}, animation{}, task{};
    std::string asset;
    // Props have their own model namespace.
    bool prop{};
    Appearance appearance() const { return prop ? Appearance{} : Appearance::of(model); }
    std::optional<unsigned> monsterModel() const {
        if (prop || asset.size() != 4 || asset[0] != 'h')
            return {};
        unsigned id = 0;
        for (size_t i = 1; i < 4; i++) {
            if (asset[i] < '0' || asset[i] > '9')
                return {};
            id = id * 10 + unsigned(asset[i] - '0');
        }
        return id;
    }
    std::optional<unsigned> formation, formationModel;
    bool moving{}, secondary{}, waitsForBoth{};
    unsigned waypoint{};
    // Negative timing scales the base turn rate. Positive timing overrides it
    // for this route and is reset to -1 when the walk completes.
    int turnTiming{};
    float turnRate{};
    unsigned extraAnimationSteps{}, effectTicks{};
    unsigned transformSpace{};
    std::optional<unsigned> modelChannel, bodyMode;
    bool preserveHeading{}, forwardMotion{};
    struct Pose {
        std::array<float, 3> rotation; // radians
        int16_t variant, remaining, initial;
        uint16_t elapsed;
    };
    std::vector<Pose> poses;
    std::optional<float> turnStep() const {
        if (turnTiming > 0 || !std::isfinite(turnRate))
            return {};
        return -float(turnTiming) * turnRate;
    }
    std::optional<bool> visible;
    std::optional<bool> effectActive;
    bool noBody{};
    std::optional<std::array<float, 3>> origin, size;

    struct Fade {
        float target, step;
    };
    struct Spin {
        float origin, radiansPerTick;
        unsigned ticks;
    };
    std::optional<float> opacity{};
    std::optional<Fade> fade{};
    std::optional<Spin> spin{};
    std::optional<unsigned> watching{};
    bool manualLook{}, scriptedAnimation{}, fixedFacing{};
    // One of five permissions, their combined gate, and the applied hold
    // on the model are distinct. A request can arrive before the model.
    bool animationGate{}, animationAllowed{}, animationPending{}, groundProjection{};
    std::optional<bool> animationHeld{};
    std::optional<float> playbackRate;
    // Presentation values for a verified live node. These never determine
    // script visibility, loot, movement or the end of an animation.
    std::optional<float> residentCoverage;
    std::optional<uint32_t> propClock;

    // The actor approach guard uses a pair of upright boxes. Padding is
    // shared by the two participants. The vertical origin is at the feet.
    std::optional<TriggerBox> body(float distance = 0) const {
        if (!origin || !size || !std::isfinite(distance) || distance < 0)
            return {};
        TriggerBox b;
        auto margin = (1.f + distance) / 2.f;
        for (unsigned k = 0; k < 3; ++k) {
            float extent = (*size)[k] + margin;
            if (!std::isfinite(extent) || extent < margin || !std::isfinite((*origin)[k]))
                return {};
            float half = extent / 2.f;
            b.low[k] = (*origin)[k] - (k == 1 ? 0 : half);
            b.high[k] = (*origin)[k] + (k == 1 ? extent : half);
        }
        return b;
    }
    std::vector<std::array<float, 3>> route;
    bool ready() const { return !moving && (!waitsForBoth || !secondary); }
    std::optional<std::array<float, 3>> destination() const {
        if (route.empty())
            return {};
        return route.back();
    }
};

// The appearance operand is adjusted for the current era before the
// formation is searched. This is independent of baseAppearance(), which
// groups costumes for identity and inventory queries.
struct Wardrobe {
    Era era{};
    bool disguise{}, earlyOutfit{}, formal{}, olderTwins{};
    unsigned model(unsigned key) const {
        auto id = key;
        bool hero = id == 0 || id == 64;
        if (era == Era::childhood) {
            if (hero)
                id = 63;
            else if (id == 67)
                id = 66;
            else if (id == 74)
                id = 86;
            else if (id == 51)
                id = 50;
        } else {
            if (disguise && hero)
                id = 122;
            if (era == Era::adulthood) {
                if (!disguise) {
                    if (earlyOutfit && hero)
                        id = 49;
                    else if (id == 51)
                        id = earlyOutfit ? 73 : 100;
                }
                if (formal) {
                    if (id == 67)
                        id = 55;
                    if (id == 74)
                        id = 57;
                }
            }
        }
        if (id == 68 || id == 69)
            id = olderTwins ? 69 : 68;
        if (id == 70 || id == 71)
            id = olderTwins ? 71 : 70;
        if (id == 54)
            id = 65;
        return id & 4095;
    }
};
struct Cast {
    Wardrobe wardrobe;
    struct Entry {
        unsigned model;
        int actor;
    };
    std::vector<Entry> slots;
    bool withWagon{};
    std::optional<int> find(Subject s) const {
        if (s.kind == Subject::Kind::fieldSlot)
            return s.id < slots.size() ? slots[s.id].actor : -1;
        if (s.kind == Subject::Kind::formation) {
            auto slot = s.id + (withWagon && s.id ? 2u : 0u);
            return slot < slots.size() ? slots[slot].actor : -1;
        }
        if (s.kind != Subject::Kind::appearance)
            return {};
        auto model = wardrobe.model(s.id);
        for (auto &x : slots)
            if (x.model == model)
                return x.actor;
        if (baseAppearance(model) == 51)
            for (auto &x : slots)
                if (x.model == 73)
                    return x.actor;
        return -1;
    }
};
// Timed operations on field models, independent of ordinary pose tracks.
struct ModelCue {
    enum class Kind { halfTurn, propContact, tint, attachment };
    Kind kind;
    Subject subject;
    unsigned prop{}, ticks{};
    std::array<float, 3> vector{};
    float value{};
    std::string resource{};
    static std::optional<ModelCue> read(const Instruction &i) {
        auto &v = i.operands;
        ModelCue e{Kind::halfTurn, Subject::decode(uint16_t(v[0]))};
        if (i.opcode == 293 || i.opcode == 358) {
            auto x = i.scalar(2);
            if (!x)
                return {};
            if (i.opcode == 293) {
                e.value = detail::fieldRound((v[1] ? -1. : 1.) * .10471975803375244f * *x);
            } else {
                e.kind = Kind::propContact;
                e.prop = v[1];
                e.value = *x;
            }
            return e;
        }
        if (i.opcode != 368 && i.opcode != 396)
            return {};
        for (unsigned k = 0; k < 3; ++k) {
            auto x = i.scalar(k + 1);
            if (!x)
                return {};
            e.vector[k] = *x;
        }
        if (i.opcode == 368) {
            auto x = i.scalar(4);
            if (!x)
                return {};
            e.kind = Kind::tint;
            e.ticks = std::max(1u, v[5] & 65535);
            e.value = detail::fieldAdd(128.f, *x);
        } else {
            if (i.literal.empty())
                return {};
            e.kind = Kind::attachment;
            e.resource = i.literal;
        }
        return e;
    }
    std::optional<float> contactStep(unsigned group, unsigned resolvedProp) const {
        if (kind != Kind::propContact)
            return {};
        return group == 8 && resolvedProp == 7 ? 4.f : value;
    }
};
struct ModelCues {
    struct Turn {
        unsigned actor{};
        bool reverse{};
        float rate{}, angle{};
    };
    struct Tint {
        unsigned actor{}, ticks{};
        std::array<float, 3> current{}, target{};
        float level{}, targetLevel{};
        // The original divides the remaining difference by the time left.
        bool advance() {
            if (!ticks)
                return false;
            for (unsigned j = 0; j < 3; ++j)
                current[j] = detail::fieldAdd(
                    current[j], detail::fieldRound(double(detail::fieldAdd(target[j], -current[j])) *
                                                   (1.f / float(ticks))));
            level = detail::fieldAdd(level, detail::fieldAdd(targetLevel, -level) / float(ticks));
            --ticks;
            return true;
        }
    };
    struct Attachment {
        unsigned actor;
        std::array<float, 3> offset;
    };
    struct Contact {
        unsigned prop, actor;
        float step;
    };
    std::optional<Turn> turn;
    std::vector<Tint> tints;
    std::vector<Attachment> attachments;
    std::vector<Contact> contacts;
};
struct Stage {
    Stamp stamp;
    std::vector<Choreography> actors;
    struct Link {
        unsigned source, target;
        float offset, distance;
    };
    std::vector<Link> links;
    bool wagon{};
    ModelCues cues;
    std::optional<Cast> cast;
    const Choreography *get(unsigned index) const { return index < actors.size() ? &actors[index] : nullptr; }
    const Choreography *resolve(Subject key, const Scripts &scripts) const {
        if (!stamp.generation || stamp != scripts.stamp)
            return nullptr;
        auto findObject = [&](unsigned index) -> const Choreography * {
            auto *b = scripts.binding(index);
            if (!b || !b->enabled)
                return nullptr;
            auto actor = b->actor();
            return actor ? get(*actor) : nullptr;
        };
        if (key.kind == Subject::Kind::fieldSlot) {
            auto slot = scriptSlot(key, scripts);
            return slot && *slot >= 0 ? get(unsigned(*slot)) : nullptr;
        }
        if (key.kind == Subject::Kind::object)
            return findObject(key.id);
        if (key.kind == Subject::Kind::definition) {
            auto entries = scripts.program().objects();
            for (unsigned i = 0; i < entries.size(); ++i)
                if (entries[i].definition == key.id)
                    return findObject(i);
            return nullptr;
        }
        // Prefer the exact costume. If the change of era left only a
        // related costume, accept it only when the family is unique.
        const Choreography *result = nullptr, *related = nullptr;
        bool ambiguous = false;
        for (auto &a : actors) {
            if (!a.formation || !a.formationModel)
                continue;
            if (key.kind == Subject::Kind::formation) {
                if (*a.formation != key.id + (wagon && key.id ? 2u : 0u))
                    continue;
            } else if (*a.formationModel != (key.id & 4095)) {
                if (baseAppearance(*a.formationModel) == baseAppearance(key.id & 4095)) {
                    ambiguous |= related != nullptr;
                    related = &a;
                }
                continue;
            }
            if (result)
                return nullptr;
            result = &a;
        }
        return result || ambiguous ? result : related;
    }
    // A known absent subject has slot -1. No value means that the
    // resolver is unavailable. Never use absence as an actor identity.
    std::optional<int> scriptSlot(Subject key, const Scripts &scripts) const {
        if (!stamp.generation || stamp != scripts.stamp)
            return {};
        if (key.kind == Subject::Kind::fieldSlot || key.kind == Subject::Kind::appearance ||
            key.kind == Subject::Kind::formation) {
            if (cast)
                return cast->find(key);
        } else {
            unsigned index = key.id;
            if (key.kind == Subject::Kind::definition) {
                auto objects = scripts.program().objects();
                index = 0;
                while (index < objects.size() && objects[index].definition != key.id)
                    ++index;
            }
            if (auto *b = scripts.binding(index))
                return b->dispatchSlot;
            return {};
        }
        return {};
    }
    std::optional<bool> test(const Instruction &step, const Scripts &scripts) const {
        if (step.opcode == 155 || step.opcode == 156 || step.opcode == 166 || step.opcode == 185 ||
            step.opcode == 290 || step.opcode == 359) {
            auto j = scriptSlot(Subject::decode(uint16_t(step.operands[0])), scripts);
            if (!j || *j < 0)
                return {};
            auto *a = get(unsigned(*j));
            if (!a)
                return {};
            if (step.opcode == 185)
                return !(a->task & 256);
            if (step.opcode == 359) {
                if (a->effectActive)
                    return !*a->effectActive;
                return {};
            }
            if (step.opcode == 290) {
                if (!a->visible || !a->playback)
                    return {};
                auto &clip = *a->playback;
                return *a->visible && (clip.position >= step.operands[1] || clip.position >= clip.limit);
            }
            if (step.opcode == 166) {
                if (!a->playback)
                    return {};
                return a->playback->ready();
            }
            return step.opcode == 156 ? !a->moving : a->ready();
        }
        if (step.opcode != 243 && step.opcode != 244 && step.opcode != 175 && step.opcode != 178)
            return {};
        auto slot = [&](unsigned j) -> std::optional<int> {
            auto key = Subject::decode(uint16_t(step.operands[j]));
            if (cast)
                return scriptSlot(key, scripts);
            if (auto *a = resolve(key, scripts))
                return int(a->actor);
            return {};
        };
        auto first = slot(0);
        if (!first)
            return {};
        // Both spatial handlers use slot zero when the requested slot
        // is absent. Equality guards compare the original slot numbers.
        auto *a = get(*first < 0 ? 0u : unsigned(*first));
        if (step.opcode == 175) {
            if (!a || !a->visible)
                return {};
            if (!*a->visible)
                return false;
            auto box = TriggerBox::read(step);
            if (!box || !a->origin)
                return {};
            return box->contains(*a->origin);
        }
        auto second = slot(1);
        if (!second)
            return {};
        if (step.opcode == 178) {
            auto *b = get(*second < 0 ? 0u : unsigned(*second));
            if (!a || !b)
                return {};
            if (a->noBody || b->noBody)
                return false;
            auto spacing = step.scalar(2);
            if (!spacing)
                return {};
            auto l = a->body(*spacing), r = b->body(*spacing);
            if (!l || !r)
                return {};
            for (unsigned k = 0; k < 3; ++k)
                if (l->high[k] < r->low[k] || l->low[k] > r->high[k])
                    return false;
            return true;
        }
        return (*first == *second) == (step.opcode == 243);
    }
};
// Evaluate one instruction at one latch. An engaged false result is a
// failed condition. A missing value describes unavailable evidence.
inline std::optional<bool> evaluate(unsigned pc, const Scripts &scripts, const Story &story,
                                    const Stage *stage = nullptr, const Supplies *stock = nullptr) {
    auto *i = scripts.program().at(pc);
    if (!i || !i->predicate() || story.stamp != scripts.stamp)
        return {};
    if (i->predicate().source == Condition::Source::stage)
        return stage ? stage->test(*i, scripts) : std::nullopt;
    return scripts.test(pc, story, stock);
}
} // namespace bianca
