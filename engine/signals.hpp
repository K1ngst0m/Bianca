#pragma once
#include "field_math.hpp"
#include "program.hpp"

namespace bianca {
// Logical requests in field scripts. IDs refer to the current edition.
// These queries never drive the mixer or acknowledge a pending signal.
struct SoundEvent {
    enum class Kind { track, stopTrack, interrupt, wait, restore, effect, stopEffect, deferredEffect };
    Kind kind;
    unsigned selector{}, group{};
    int outgoing{}, incoming{};
    unsigned mode{};
    static std::optional<SoundEvent> read(const Instruction &i) {
        auto &v = i.operands;
        auto timer = [](uint16_t raw) { return raw == 65535 ? 15 : int(int16_t(raw)); };
        switch (i.opcode) {
        case 283:
            if (v[0] == 18)
                return SoundEvent{Kind::deferredEffect, 11, 0};
            return {};
        case 315:
            return SoundEvent{Kind::track, v[0], 0, timer(v[1]), timer(v[2]), v[3]};
        case 316:
            return SoundEvent{Kind::stopTrack, 0, 0, int(uint16_t(v[0]))};
        case 317:
            return SoundEvent{Kind::interrupt, v[0]};
        case 318:
            return SoundEvent{Kind::wait, v[0]};
        case 342:
            return SoundEvent{Kind::restore, 0, 0, timer(v[0]), timer(v[1]), v[2]};
        // The extended play command consumes three more words. This
        // runtime still submits the same group and selector at unity.
        case 345:
        case 356:
            return SoundEvent{Kind::effect, v[1], v[0]};
        case 394:
        case 406:
            return SoundEvent{Kind::stopEffect, v[1], v[0], i.opcode == 406 ? int(int16_t(v[2])) : 0};
        default:
            return {};
        }
    }
};
struct TrackState {
    std::optional<unsigned> selected, saved, playing;
    std::array<std::optional<unsigned>, 51> tracks{};
    bool effectPending{};
    std::optional<unsigned> resolve(const SoundEvent &s) const {
        using K = SoundEvent::Kind;
        if (s.kind == K::restore)
            return saved;
        if (s.kind != K::track && s.kind != K::interrupt && s.kind != K::wait)
            return {};
        return s.selector < tracks.size() ? tracks[s.selector] : std::nullopt;
    }
};
struct CueTransform {
    using Point = std::array<float, 3>;
    Point position{}, radians{}, scale{};
    unsigned duration{}, mode{};
};
// This tween snapshots two actor positions once, then changes its radius
// and intensity independently of later movement.
struct FocusEffect {
    bool release{};
    std::array<Subject, 2> subjects{};
    unsigned ticks{};
    float radius{}, endRadius{}, intensity{}, endIntensity{};
    static std::optional<FocusEffect> read(const Instruction &i) {
        if (i.opcode != 284 && i.opcode != 285)
            return {};
        FocusEffect f;
        f.release = i.opcode == 285;
        auto v = i.operands[f.release ? 0 : 2];
        if (v > 3)
            return {};
        if (!f.release)
            f.subjects = {Subject::decode(i.operands[0]), Subject::decode(i.operands[1])};
        f.ticks = v >= 2 ? 1 : 40;
        f.radius = 300;
        f.endRadius = 128;
        f.endIntensity = v & 1 ? 1.f : .5f;
        if (f.release) {
            std::swap(f.radius, f.endRadius);
            std::swap(f.intensity, f.endIntensity);
        }
        return f;
    }
};
struct FocusTween {
    bool entering{};
    int remaining{};
    float radius{}, intensity{}, radiusStep{}, intensityStep{};
    std::array<std::array<float, 3>, 2> points{};
};

struct EffectEvent {
    enum class Kind {
        loop,
        transform,
        reset,
        attach,
        channelFlag,
        play,
        stop,
        wait,
        advance,
        advanceOnly,
        shake,
        position
    };
    Kind kind;
    unsigned channel{};
    unsigned bank{}, mode{}, ticks{};
    std::optional<Subject> subject{};
    std::optional<CueTransform> transform{};
    float value{};
    static std::optional<EffectEvent> read(const Instruction &i) {
        auto &v = i.operands;
        EffectEvent e{Kind::loop, v[0]};
        switch (i.opcode) {
        case 200:
            e.mode = bool(v[1]);
            break;
        case 201:
        case 400: {
            bool relative = i.opcode == 400;
            e.kind = relative ? Kind::position : Kind::transform;
            if (relative)
                e.subject = Subject::decode(uint16_t(v[1]));
            auto &t = e.transform.emplace();
            for (unsigned k = 0; k < 3; k++) {
                auto a = i.scalar(k + 1 + relative);
                if (!a)
                    return {};
                t.position[k] = *a;
                if (!relative) {
                    auto b = i.scalar(k + 4), c = i.scalar(k + 7);
                    if (!b || !c)
                        return {};
                    t.radians[k] = (*b * 3.141592653589793f) * (1.f / 180.f);
                    t.scale[k] = *c;
                }
            }
            if (!relative) {
                t.duration = v[10];
                t.mode = v[11];
            }
            break;
        }
        case 202:
        case 208:
            e.kind = Kind::reset;
            break;
        case 203:
            e.kind = Kind::attach;
            e.subject = Subject::decode(uint16_t(v[1]));
            break;
        case 204:
            e.kind = Kind::channelFlag;
            e.mode = bool(v[1]);
            break;
        case 205:
            e.kind = Kind::play;
            e.bank = v[1];
            e.mode = bool(v[2]);
            e.ticks = v[3];
            break;
        case 206:
            e.kind = Kind::stop;
            break;
        case 207:
            e.kind = Kind::wait;
            break;
        case 227:
            e.kind = Kind::advance;
            e.channel = 0;
            e.ticks = v[0];
            break;
        case 395:
            e.kind = Kind::advanceOnly;
            e.ticks = v[1];
            break;
        case 398: {
            e.kind = Kind::shake;
            auto a = i.scalar(1);
            if (!a)
                return {};
            e.value = *a == -1 ? .1f : *a == -2 ? .3f : *a == -3 ? 1.f : *a;
            break;
        }
        default:
            return {};
        }
        return e;
    }
};
// Markers and emitters have distinct key spaces. A relative start takes
// one sample of the actor. Only a separate follow request binds an emitter.
enum class MarkerKind { question, exclamation, other };
constexpr MarkerKind markerKind(unsigned id) {
    return id == 0 ? MarkerKind::question : id == 1 ? MarkerKind::exclamation : MarkerKind::other;
}
struct VisualEvent {
    enum class Kind { mark, erase, emit, stop, stopAll, follow };
    Kind kind;
    unsigned key{}, resource{}, variant{};
    std::optional<Subject> subject{};
    std::optional<CueTransform::Point> position{};
    static std::optional<VisualEvent> read(const Instruction &i) {
        const auto &v = i.operands;
        auto key = unsigned(uint16_t(v[0]));
        VisualEvent e{Kind::mark, key};
        unsigned first;
        switch (i.opcode) {
        case 133:
        case 135:
            e.resource = v[1];
            if (i.opcode == 135)
                e.subject = Subject::decode(uint16_t(v[5]));
            first = 2;
            break;
        case 134:
            return VisualEvent{Kind::erase, key};
        case 363:
        case 397:
            e.kind = Kind::emit;
            e.resource = v[1];
            e.variant = v[2];
            if (i.opcode == 397)
                e.subject = Subject::decode(uint16_t(v[3]));
            first = i.opcode == 397 ? 4 : 3;
            break;
        case 364:
            return VisualEvent{key >= 32768 ? Kind::stopAll : Kind::stop, key};
        case 401:
            e.kind = Kind::follow;
            e.subject = Subject::decode(uint16_t(v[1]));
            first = 2;
            break;
        default:
            return {};
        }
        auto &point = e.position.emplace();
        for (unsigned j = 0; j < 3; ++j) {
            auto axis = i.scalar(first + j);
            if (!axis || !std::isfinite(*axis))
                return {};
            point[j] = *axis;
        }
        return e;
    }
};
struct FieldMarker {
    unsigned slot{}, key{}, handle{};
    std::optional<unsigned> resource{};
    CueTransform::Point position{};
    MarkerKind kind() const { return resource ? markerKind(*resource) : MarkerKind::other; }
};
struct Emitter {
    unsigned slot{}, key{}, handle{};
    bool attached{};
    std::optional<unsigned> actor{};
    std::optional<CueTransform::Point> offset{};
};
struct EffectPath {
    unsigned channel{}, current{}, elapsed{};
    bool loop{}, channelFlag{};
    std::vector<CueTransform> steps;
    const CueTransform *active() const { return current < steps.size() ? &steps[current] : nullptr; }
};
// Requests to scene controllers. A running controller can refuse a request.
struct AmbientCue {
    enum class Kind { light, point, timed, preset, stop, queue, start, reset, seasons };
    Kind kind;
    unsigned slot{}, resource{}, variant{};
    int ticks{};
    std::optional<std::array<float, 3>> position{};
    float power{}, decay{};
    std::optional<std::array<float, 3>> direction() const {
        if (kind != Kind::point)
            return {};
        using V = std::array<float, 3>;
        constexpr V axes[]{{0, 1.1f, .6f}, {.6f, 1.1f, 0}, {0, 1.1f, -.6f}, {-.6f, 1.1f, 0}};
        return axes[variant & 3];
    }
    static std::optional<AmbientCue> read(const Instruction &i) {
        using K = Kind;
        auto &v = i.operands;
        if (i.opcode == 283) {
            switch (v[0]) {
            case 0:
                return AmbientCue{K::queue, 0, 1};
            case 1:
                return AmbientCue{K::start, 0, 8};
            case 2:
                return AmbientCue{K::preset, 0, 3};
            case 3:
                return AmbientCue{K::preset, 0, 4};
            case 5:
                return AmbientCue{K::reset, 0, 0, 0, 15};
            case 23:
                return AmbientCue{K::seasons};
            case 32:
                return AmbientCue{K::preset, 0, 1};
            case 33:
                return AmbientCue{K::stop};
            default:
                return {};
            }
        }
        if (i.opcode == 300) {
            auto a = i.scalar(0), b = i.scalar(1);
            if (!a || !b)
                return {};
            AmbientCue r{K::light};
            r.power = *a;
            r.decay = *b;
            return r;
        }
        if (i.opcode != 291 && i.opcode != 301 && i.opcode != 303)
            return {};
        AmbientCue e{K::preset, 0, 5};
        if (i.opcode == 291) {
            e.kind = K::timed;
            e.resource = 9;
            e.ticks = int8_t(v[3] & 255);
        }
        if (i.opcode == 301) {
            if (v[0] >= 4)
                return {};
            e.kind = K::point;
            e.resource = v[0] + 10;
            e.slot = v[0];
            e.variant = v[1] & 3;
        }
        std::array<float, 3> p;
        for (unsigned k = 0; k < 3; ++k) {
            auto x = i.scalar(k + (e.kind == K::point ? 2 : 0));
            if (!x)
                return {};
            p[k] = *x;
        }
        e.position = p;
        return e;
    }
};
struct Atmosphere {
    struct Light {
        float power, decay;
        float advance() {
            float shown = std::min(1.f, power);
            power = shown > 0 ? std::max(0.f, detail::fieldAdd(shown, -decay)) : 0;
            return shown;
        }
    };
    struct Seasons {
        unsigned tick, count;
        bool second;
        // Return the one-shot switch of the scene resource set.
        bool advance() {
            auto t = tick;
            if (tick >= 2580)
                return false;
            if (((t > 570 && t < 900) || (t > 1270 && t < 1760)) && t % 3 == 0)
                count = std::min(100u, count + 1);
            if (((t > 900 && t < 1210) || (t > 2320 && t < 2560)) && t % 2 == 0 && count)
                --count;
            if (t == 1270)
                second = true;
            ++tick;
            return t == 1270;
        }
    };
    struct Channel {
        unsigned resource;
        std::array<float, 3> position;
        bool playing;
    };
    std::optional<Light> light;
    std::optional<Seasons> seasons;
    std::array<std::optional<Channel>, 4> channels;
    bool enabled{}, queued{}, sourceActive{}, poolActive{};
    std::optional<unsigned> preset;
    std::optional<int> timed;
    bool canStart(const AmbientCue &e) const {
        switch (e.kind) {
        case AmbientCue::Kind::start:
            return preset == 1 && !sourceActive;
        case AmbientCue::Kind::timed:
            return !timed;
        case AmbientCue::Kind::reset:
            return !poolActive;
        default:
            return true;
        }
    }
};
} // namespace bianca
