#pragma once
#include "geometry.hpp"
#include "line.hpp"
#include "screen.hpp"
#include "stage.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace bianca {
// Presentation policy, in scene units per simulation tick. A discontinuity
// snaps to the measured sample. No rendering decision feeds the simulation.
struct FrameOptions {
    bool collision{}, ship{};
    float actorStep = 16, cameraStep = 64, cameraCosine = .5f;
    unsigned maxFrontGap = 4;
};

namespace detail {
inline float fraction(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.f, 1.f) : 1.f;
}
using Point3 = std::array<float, 3>;
inline bool nearby(const Point3 &a, const Point3 &b, float limit) {
    float d = 0;
    for (unsigned i = 0; i < 3; ++i) {
        float dx = a[i] - b[i];
        d += dx * dx;
    }
    return std::isfinite(d) && limit >= 0 && d <= limit * limit;
}
template <size_t N>
inline std::array<float, N> blendDirection(const std::array<float, N> &a, const std::array<float, N> &b,
                                           float t) {
    // An exact half turn has two possible paths. Do not invent a turn.
    if (t <= 0)
        return a;
    if (t >= 1 || a == b)
        return b;
    auto result = b;
    float norm = 0;
    for (unsigned i = 0; i < N; ++i) {
        result[i] = std::lerp(a[i], b[i], t);
        norm += result[i] * result[i];
    }
    if (!std::isfinite(norm) || norm < 1e-8f)
        return b;
    float scale = 1 / std::sqrt(norm);
    if constexpr (N == 2) {
        // Facing is an XZ basis vector. Preserve its length, including
        // stationary non-unit values on scaled actor transforms.
        const auto length = std::lerp(std::hypot(a[0], a[1]), std::hypot(b[0], b[1]), t);
        if (!std::isfinite(length))
            return b;
        scale *= length;
    }
    for (auto &v : result)
        v *= scale;
    return result;
}
inline Point3 pointBetween(Point3 a, const Point3 &b, float t) {
    for (unsigned i = 0; i < 3; ++i)
        a[i] = std::lerp(a[i], b[i], t);
    return a;
}
} // namespace detail

struct ActorMotion {
    uint64_t instance{};
    // First observed tick of the current animation on this binding.
    // A restore cannot tell us how long it was playing before observation.
    enum class Start { none, bind, changed, activated, rewind };
    uint64_t animationSince{}, action{};
    Start start{};
    // Sampling a held pose is still a sample. Displacement times are
    // observations, not an assertion about collision or foot contact.
    uint64_t sampled{}, movedAt{}, previousMove{}, segment{};
    bool continuous{};
    Pose previous{}, current{};
    Pose pose(float alpha) const {
        if (!continuous)
            return current;
        auto t = detail::fraction(alpha);
        return {detail::pointBetween(previous.xyz, current.xyz, t),
                detail::blendDirection(previous.facing_xz, current.facing_xz, t), true};
    }
};

// A self-contained observation. String views, rows and spans point at this
// frame's own storage, never into the simulation or the preceding frame.
struct Frame {
    View logic{};
    Field field{};
    Stage stage{};
    Screen screen{};
    std::optional<uint32_t> queuedFlash, visibleFlash;
    Line line{};
    Collision collision{};
    std::optional<Rig> ship;
    std::vector<ActorMotion> motion;
    uint64_t binding{}, cameraSegment{};
    bool ready{}, continuous{}, cameraContinuous{};
    Delivery delivery = Delivery::snapshot;
    std::optional<Camera> camera(float alpha) const {
        const auto &now = logic.display.camera;
        if (!cameraContinuous)
            return now;
        const auto t = detail::fraction(alpha);
        return Camera{detail::blendDirection(prior.forward, now->forward, t),
                      detail::pointBetween(prior.eye, now->eye, t)};
    }
    // Call once on the receiving thread. Handles dropped frames and
    // repeated draws independently of the capture thread's delivery.
    Delivery consume(Cursor &reader, auto &&onEvent) const {
        auto next = reader.consume(logic);
        if (next == Delivery::events)
            for (auto &e : logic.events)
                onEvent(e);
        return next;
    }
    Frame(const Frame &) = delete;
    Frame &operator=(const Frame &) = delete;

  private:
    friend class FrameStream;
    Frame() = default;
    Camera prior{};
    std::deque<std::string> strings;
    std::vector<Actor> actors;
    std::vector<Row> rows;
    std::vector<Panel> panels;
    std::vector<Member> party;
    std::vector<Enemy> enemies;
    std::vector<Item> bag;
    std::vector<Event> events;
    std::vector<uint16_t> stack;

    void keep(std::string_view &text) {
        text = text.empty() ? std::string_view{} : std::string_view(strings.emplace_back(text));
    }
    template <class T> static void own(std::span<const T> &src, std::vector<T> &storage) {
        if (!src.empty())
            storage.assign(src.begin(), src.end());
        src = storage;
    }
    void read(const Session &session, const FrameOptions &options) {
        logic = session.view();
        keep(logic.map);
        keep(logic.loading);
        keep(logic.message.text);
        own(logic.actors, actors);
        own(logic.party, party);
        own(logic.stack, stack);
        own(logic.bag, bag);
        own(logic.enemies, enemies);
        own(logic.events, events);
        own(logic.panels, panels);
        size_t count = 0;
        for (auto &p : panels)
            count += p.rows.size();
        rows.reserve(count);
        for (auto &p : panels) {
            keep(p.title);
            const auto start = rows.size();
            for (auto row : p.rows) {
                keep(row.text);
                rows.push_back(row);
            }
            p.rows = std::span(rows).subspan(start);
        }
        for (auto &member : party)
            keep(member.name);
        for (auto &e : enemies)
            keep(e.name);
        const auto t = logic.stamp;
        if (session.field(t, field)) {
            for (unsigned i = 0; i < field.count; ++i)
                if (auto &id = field.cast[i].member)
                    keep(id->name);
        } else
            field = {};
        session.displayStage(t, stage);
        queuedFlash = session.fieldFlash(t);
        session.screen(t, screen);
        if (session.line(t, line)) {
            line.session = nullptr;
            keep(line.script);
            keep(line.voiceTag);
            keep(line.speaker.label);
            if (line.speaker.member)
                keep(line.speaker.member->name);
        } else
            line = {};
        if (options.ship)
            ship = session.ship(t);
        if (options.collision)
            session.collision(t, collision);
    }
};

// The two most recent distinct submissions observed on the field front
// page. Retain this value by copy. Rendering never consumes logic events.
struct FrontSpan {
    std::shared_ptr<const Frame> from, to;
    uint64_t ticks{};
    bool changed{}, continuous{};
    ActorMotion motion(unsigned index) const {
        if (!to || index >= to->motion.size())
            return {};
        ActorMotion result = to->motion[index];
        result.continuous = continuous && from && index < from->motion.size() && result.segment &&
                            from->motion[index].segment == result.segment;
        result.previous = result.continuous ? from->motion[index].current : result.current;
        return result;
    }
    std::optional<Camera> camera(float alpha) const {
        if (!to)
            return {};
        auto now = to->logic.display.camera;
        if (!continuous || !from || !now || !to->cameraSegment || from->cameraSegment != to->cameraSegment ||
            !from->logic.display.camera)
            return now;
        auto &prior = *from->logic.display.camera;
        auto t = detail::fraction(alpha);
        return Camera{detail::blendDirection(prior.forward, now->forward, t),
                      detail::pointBetween(prior.eye, now->eye, t)};
    }
};

// One stream per consumer. Capture on the simulation thread. Pass the
// resulting immutable frame to any renderer, including a slower one.
class FrameStream {
    FrameOptions options;
    const Session *source{};
    std::shared_ptr<const Frame> last;
    FrontSpan frontPair;
    Cursor cursor;
    uint64_t binding{}, serial{};

    bool sameActor(const Frame &now, const Participant &a) const {
        auto i = a.actor.index;
        if (!now.continuous || i >= last->motion.size())
            return false;
        auto *b = last->field.actor(i);
        auto *node = now.stage.get(i), *old = last->stage.get(i);
        if (!b || !node || !old || a.attached != b->attached || a.role != b->role ||
            a.formation != b->formation || a.actor.instance != b->actor.instance ||
            a.actor.model != b->actor.model || a.actor.slot != b->actor.slot ||
            a.member.has_value() != b->member.has_value() || node->asset != old->asset ||
            node->model != old->model || node->prop != old->prop)
            return false;
        return !a.member || a.member->record == b->member->record;
    }
    void track(Frame &now) {
        const auto &v = now.logic;
        now.ready = v.scene == Scene::battle ||
                    ((v.scene == Scene::field || v.scene == Scene::world) && now.field.stamp == v.stamp &&
                     now.stage.stamp == v.stamp && now.stage.actors.size() == now.field.count);
        now.continuous = now.ready && last && last->ready && now.delivery == Delivery::events &&
                         last->logic.map == v.map && last->logic.scene == v.scene;
        if (!now.continuous && now.ready)
            ++binding;
        now.binding = now.ready ? binding : 0;
        if (now.continuous && last->logic.display.camera && v.display.camera) {
            now.prior = *last->logic.display.camera;
            const auto &camera = *v.display.camera;
            float dot = 0;
            for (unsigned i = 0; i < 3; ++i)
                dot += now.prior.forward[i] * camera.forward[i];
            now.cameraContinuous =
                dot >= options.cameraCosine && detail::nearby(now.prior.eye, camera.eye, options.cameraStep);
        }
        if (v.display.camera && now.ready)
            now.cameraSegment = now.cameraContinuous ? last->cameraSegment : ++serial;
        now.motion.reserve(now.field.count);
        for (auto &a : now.field.actors()) {
            ActorMotion sample;
            sample.current = sample.previous = a.actor.pose;
            if (now.ready && a.actor.pose.valid)
                sample.sampled = v.stamp.tick;
            using Start = ActorMotion::Start;
            if (now.ready && sameActor(now, a)) {
                unsigned i = a.actor.index;
                auto &old = last->motion[i];
                sample.instance = old.instance;
                auto &clip = now.stage.actors[i].playback;
                auto &prev = last->stage.actors[i].playback;
                if (a.animation != last->field.cast[i].animation)
                    sample.start = Start::changed;
                else if (clip && prev && clip->active) {
                    if (!prev->active)
                        sample.start = Start::activated;
                    else if (clip->position < prev->position)
                        sample.start = Start::rewind;
                }
                sample.action = old.action;
                sample.animationSince = old.animationSince;
                sample.continuous = a.attached && old.current.valid && sample.current.valid &&
                                    now.stage.actors[i].visible == last->stage.actors[i].visible &&
                                    detail::nearby(old.current.xyz, sample.current.xyz, options.actorStep);
                if (sample.continuous) {
                    sample.previous = old.current;
                    sample.segment = old.segment;
                    sample.previousMove = old.previousMove;
                    sample.movedAt = old.movedAt;
                    if (sample.previous.xyz != sample.current.xyz) {
                        sample.previousMove = old.movedAt;
                        sample.movedAt = v.stamp.tick;
                    }
                }
            } else if (now.ready) {
                sample.instance = ++serial;
                sample.start = Start::bind;
            }
            if (sample.sampled && !sample.segment)
                sample.segment = ++serial;
            if (sample.start != Start::none) {
                sample.action = ++serial;
                sample.animationSince = v.stamp.tick;
            }
            now.motion.push_back(sample);
        }
    }

  public:
    explicit FrameStream(FrameOptions settings = {}) : options(settings) {}
    // The latch whose field submission is on the front page, even if
    // the simulation is already between scenes. Not a fixed UI delay.
    std::shared_ptr<const Frame> front() const { return frontPair.to; }
    FrontSpan span() const { return frontPair; }
    void reset() {
        source = nullptr;
        last.reset();
        frontPair = {};
        cursor = {};
    }
    std::shared_ptr<const Frame> capture(const Session &session) {
        const auto &v = session.view();
        if (!v.stamp.generation) {
            reset();
            return {};
        }
        if (source != &session)
            reset();
        const auto delivery = cursor.consume(v);
        if (delivery == Delivery::duplicate) {
            frontPair.changed = false;
            return last;
        }
        if (delivery == Delivery::stale)
            return {};
        auto frame = std::shared_ptr<Frame>(new Frame);
        frame->delivery = delivery;
        frame->read(session, options);
        track(*frame);
        const auto submitted = v.display.visible.submitted;
        auto &p = frontPair;
        p.changed = false;
        if (!submitted || !last || v.stamp.tick != last->logic.stamp.tick + 1)
            p = {};
        else if (last->logic.display.queued.submitted == submitted) {
            p.from = std::move(p.to);
            p.to = last;
            p.changed = true;
            p.ticks = p.from ? submitted - p.from->logic.stamp.tick : 0;
            p.continuous = p.from && p.to->binding && p.from->binding == p.to->binding && p.ticks &&
                           p.ticks <= options.maxFrontGap;
        } else if (p.to && p.to->logic.stamp.tick != submitted)
            p = {};
        if (p.to) {
            frame->visibleFlash = p.to->queuedFlash;
            if (p.to->binding != frame->binding || v.stamp.tick - submitted > options.maxFrontGap)
                p.continuous = false;
        }
        source = &session;
        last = std::move(frame);
        return last;
    }
};
} // namespace bianca
