#pragma once
#include "scripts.hpp"
#include "guest_actor.hpp"
#include "topics.hpp"
#include "landmark_reader.hpp"
#include "cue_reader.hpp"
#include "memory.hpp"

namespace bianca::detail {
struct ScriptReader {
    Memory m;
    static constexpr unsigned root = 0x84d950, vm = root + 816;

    std::optional<PropAccess> prop(unsigned row, unsigned key) const {
        constexpr unsigned root = 0x843930;
        PropAccess p{m.half(row + 576)};
        int slot = m.read<int16_t>(row + 606);
        if (slot < 0)
            return p;
        auto size = m.half(root + 484);
        if (size > 64 || unsigned(slot) >= size)
            return {};
        auto source = root + 34112 + 8 * unsigned(slot);
        unsigned lock = m.bytes[source + 6];
        if (lock != 0 && lock != 4)
            return {};
        p.treasure = Treasure::decode(key, m.half(source), m.read<int16_t>(source + 2),
                                      lock == 4 ? std::optional<unsigned>(m.half(source + 4)) : std::nullopt);
        if (!p.treasure)
            return {};
        return p;
    }
    std::optional<ResidentMotion> motion(unsigned row) const {
        ResidentMotion r;
        unsigned flags = m.half(row + 138);
        r.fixedFacing = flags & 2;
        r.looping = flags & 4;
        r.followsLeader = flags & 64;
        if (flags & 2048) {
            auto amplitude = m.read<float>(row + 172), rate = m.read<float>(row + 176),
                 phase = m.read<float>(row + 180);
            if (std::isfinite(amplitude) && std::isfinite(rate) && std::isfinite(phase))
                r.bob = ResidentMotion::Bob{amplitude, rate, phase};
        }
        r.running = flags & 8;
        r.ready = flags & 1024;
        r.physics = m.bytes[row + 136] & 3;
        r.duration = m.half(row + 140);
        r.counter = m.half(row + 142);
        r.verticalVelocity = m.read<float>(row + 152);
        if (!std::isfinite(r.verticalVelocity))
            return {};
        if (flags & 32) {
            float x = m.read<float>(row + 160), z = m.read<float>(row + 168);
            if (!std::isfinite(x) || !std::isfinite(z))
                return {};
            r.groundReference = {{x, z}};
        }
        auto &path = r.path;
        path.count = m.word(row + 32);
        if (path.count > 7)
            return {};
        if (path.count) {
            path.progress = m.read<float>(row + 36);
            if (!std::isfinite(path.progress))
                return {};
            if (r.duration)
                path.increment = 1.f / float(r.duration);
            for (unsigned i = 0; i < path.count; ++i) {
                auto &p = path.points[i];
                p = m.read<FieldCurve::Point>(row + 40 + 12 * i);
                for (float f : p)
                    if (!std::isfinite(f))
                        return {};
            }
        }
        return r;
    }
    std::optional<std::array<float, 3>> point() const {
        auto valid = [&](unsigned p) { return p >= 0x480000 && p <= m.bytes.size() - 560 && !(p & 3); };
        auto root = m.word(0x7b50a0);
        if (!valid(root))
            return {};
        auto node = m.word(root);
        if (!valid(node))
            return {};
        auto vehicle = m.word(node);
        if (vehicle && !valid(vehicle))
            return {};
        auto p = vehicle ? vehicle + 544 : root + 240;
        if ((p & 15) || m.read<float>(p + 12) != 1)
            return {};
        auto at = m.read<std::array<float, 3>>(p);
        for (auto q : at)
            if (!std::isfinite(q))
                return {};
        return at;
    }
    std::optional<bool> windowsClosed(bool commandBusy) const {
        if (commandBusy || m.half(0x7452c0))
            return false;
        unsigned table = m.word(0x72e684);
        if (table < 0x480000 || table > m.bytes.size() - 30 * 2884 || (table & 1))
            return {};
        for (unsigned j = 0; j < 30; ++j, table += 2884)
            if (m.half(table + 2154) && m.read<int8_t>(table + 2170) > 0)
                return false;
        return true;
    }
    // Query only channels used by the loaded event program. A running
    // channel can clear its latch as a side effect. Observation never does.
    std::optional<bool> trackReady(unsigned channel, const TrackState &t) const {
        if (!m.word(0x704aec))
            return true;
        if (channel >= t.tracks.size() || !t.tracks[channel])
            return {};
        auto sound = *t.tracks[channel];
        if (t.playing == sound)
            return false;
        unsigned bit = 9500 + sound;
        return !(m.bytes[0x84ca80 + bit / 8] & (1u << (bit % 8)));
    }
    FieldConditions conditions() const {
        FieldConditions c;
        auto valid = [&](unsigned p) { return p >= 0x480000 && p <= m.bytes.size() - 416 && !(p & 3); };
        auto pad = m.word(0x7058e8), player = m.word(0x7b50a0), party = m.word(0x7ae370);
        bool restricted = m.bytes[0x84da36] != 0;
        if (valid(pad) && (!restricted || valid(player)))
            c.input = FieldInput{m.half(pad + 80),
                                 bool(m.word(pad + 400) || m.word(pad + 404)),
                                 bool(m.word(pad + 408) || m.word(pad + 412)),
                                 !restricted || bool(m.word(player + 308) & 1),
                                 m.half(pad + 84),
                                 m.half(pad + 88)};
        auto mode = m.half(0x7454b2);
        bool commandBusy = m.read<int16_t>(0x7451f8) > 0 || m.half(0x91f43c);
        bool empty = !m.word(root + 220);
        bool unlocked = !(m.bytes[root + 224] & 2);
        c.messageReady = empty && (restricted ? unlocked : mode == 2 && !commandBusy);
        c.windowsClosed = windowsClosed(commandBusy);
        c.battleStartReady = empty && unlocked && !mode && !(m.word(0x705528) & 1);
        auto state = m.word(0x7a2d40);
        c.battleIdle = state == 0 || state > 6;
        c.souvenirMenuClosed = !m.bytes[0x79b390];
        c.sceneSync = m.bytes[root + 231] && m.bytes[root + 232];
        auto offset = m.read<float>(0x7b52f0);
        if (std::isfinite(offset))
            c.offsetZero = offset == 0;
        if (valid(party) && valid(player)) {
            auto mode = m.word(party + 124), flags = m.word(player + 308);
            c.travelReady = (!mode || mode > 3) && (!m.word(0x704abc) || ((flags & 0x4009) == 0x4009));
        }
        if (valid(player))
            c.worldByteClear = !m.bytes[player + 40];
        if (valid(party))
            c.travelMode = m.word(party + 124);
        c.travelOverride = m.bytes[0x7ae370 + 27946] || m.bytes[0x7ae370 + 27947];
        c.cameraMode = m.word(0x81b678);
        return c;
    }
    FieldTuning tuning() const {
        constexpr unsigned party = 0x7ae370;
        FieldTuning t;
        t.relativeFollowers = m.bytes[party + 81] != 0;
        t.seekTransport = m.bytes[0x7b5343] != 0;
        t.resetFormation = m.bytes[0x7b5096] != 0;
        t.fieldHold = m.bytes[0x84c072] & 16;
        auto root = m.word(party);
        if (root >= 0x480000 && root <= m.bytes.size() - 136 && !(root & 3))
            t.routeBit = bool(m.word(root + 132) & 1);
        auto g = m.read<float>(0x7b7834);
        if (g >= 0 && g <= .6f)
            t.gravity = g;
        auto waiting = m.half(party + 132), fading = m.half(party + 134);
        if (waiting || fading) {
            auto o = m.read<std::array<float, 3>>(party + 112);
            auto step = m.read<float>(party + 44), radius = m.read<float>(party + 48);
            auto target = m.read<float>(0x7b52e8), rate = m.read<float>(0x7b52ec);
            if (std::isfinite(o[0]) && std::isfinite(o[1]) && std::isfinite(o[2]) && std::isfinite(step) &&
                std::isfinite(radius) && std::isfinite(target) && std::isfinite(rate))
                t.followers = FieldTuning::Return{o, step, radius, target, rate, waiting, fading};
        }
        return t;
    }
    bool program(Scripts &out) const {
        unsigned p = m.word(root + 768);
        if ((p < 0x480010 && !GuestActor::expanded(m) && !GuestActor::cabin(m)) || p > m.bytes.size() - 288 || (p & 3) ||
            m.word(p - 16) != 0x54534341)
            return false;
        unsigned n = m.word(p - 4);
        if (n < 288 || n > 65536 || n > m.bytes.size() - p || m.word(root + 772) != m.word(p + 16) ||
            m.word(p + 20) != m.word(0x704d34))
            return false;
        // The complete relocated body is the cache key. The world can change
        // without changing the last local map name.
        auto data = m.bytes.subspan(p, n);
        if (out.relocation == p && out.image.size() == n && !std::memcmp(out.image.data(), data.data(), n))
            return true;
        if (!out.program_.loadBody(data, p))
            return false;
        out.reactions_ = Reactions(out.program_);
        out.cues.clear();
        out.tracks.clear();
        for (auto &i : out.program_.instructions()) {
            auto arg = i.operands[0];
            if (i.opcode == 318 && arg < out.conditions.trackReady.size() &&
                std::find(out.tracks.begin(), out.tracks.end(), arg) == out.tracks.end())
                out.tracks.push_back(arg);
            if (i.opcode == 207 && arg < out.cueReady.size() &&
                std::find(out.cues.begin(), out.cues.end(), arg) == out.cues.end())
                out.cues.push_back(arg);
        }
        out.image.assign(data.begin(), data.end());
        out.relocation = p;
        return true;
    }

    bool bind(Scripts &out) const {
        using Kind = ScriptObject::Kind;
        auto objects = out.program().objects();
        out.guests.fill(std::nullopt);
        constexpr unsigned party = 0x7ae370;
        auto available = m.word(party + 296);
        for (unsigned j = 0; j < out.guests.size() && j < available && available <= 256; ++j) {
            auto id = m.half(party + 304 + j * 2);
            if (id >= 256)
                continue;
            auto state = 0x788030u + 348 * id;
            auto who = m.half(state + 54);
            if (m.half(state + 56) != id || who >= Rules::peopleCount)
                continue;
            auto model = m.half(0x6e5210 + 2 * (who == 10 ? 2 : who));
            if (model != 0xffff)
                out.guests[j] = Scripts::Guest{id, model};
        }
        out.bindings.resize(objects.size());
        for (auto &object : out.bindings) {
            object.actors.clear();
            object.dispatchSlot.reset();
            object.residentReady.reset();
            object.residentThroughObstacle.reset();
            object.propThroughObstacle.reset();
            object.motion.reset();
            object.prop.reset();
        }
        for (unsigned i = 0; i < objects.size(); ++i)
            out.bindings[i].enabled = m.bytes[root + 776 + i / 8] & (1u << (i % 8));
        unsigned count = m.word(0x7fb7b8);
        if (count > 256)
            return false;
        // The game's resident and prop registries use different records.
        // Neither registry is indexed by model number or by formation rank.
        struct Registry {
            Kind kind;
            unsigned start, length, stride, key, actor, formation, capacity;
        };
        constexpr Registry tables[]{{Kind::resident, 0x822d00, 17256, 192, 144, 184, 11, 90},
                                    {Kind::prop, 0x843930, 480, 112, 596, 600, 10, 320}};
        out.searchPoints.clear();
        const auto kinds = m.read<std::array<uint16_t, 5>>(0x6e3eb8);
        for (const auto &r : tables) {
            auto size = m.word(r.start + r.length);
            if (size > r.capacity)
                return false;
            for (unsigned i = 0; i < size; ++i) {
                const auto row = r.start + i * r.stride;
                const auto key = m.word(row + r.key), actor = m.word(row + r.actor);
                // The proximity check scans the prop directory even if no
                // render actor is currently bound to the object.
                if (r.kind == Kind::prop && i < 300 &&
                    std::find(kinds.begin(), kinds.end(), m.half(row + 576)) != kinds.end()) {
                    auto queued = [&](unsigned offset) -> std::optional<bool> {
                        auto list = r.start + offset;
                        unsigned count = m.bytes[list];
                        if (count > 4)
                            return {};
                        for (unsigned j = 0; j < count; ++j)
                            if (m.half(list + 2 + 2 * j) == i)
                                return true;
                        return false;
                    };
                    auto flags = m.bytes[row + 609];
                    out.searchPoints.push_back({m.read<std::array<float, 3>>(row + 512),
                                                20u * m.bytes[r.start + 35321] + m.bytes[row + 610], i, key,
                                                m.half(row + 576), bool(flags & 1), bool(flags & 4),
                                                queued(35286), queued(35300)});
                }
                if (key >= objects.size() || objects[key].kind != r.kind)
                    return false;
                auto &slot = out.bindings[key].dispatchSlot;
                if (!slot && r.kind == Kind::prop && i < 300 && out.bindings[key].enabled)
                    out.bindings[key].prop = prop(row, key);
                if (!slot && r.kind == Kind::prop)
                    out.bindings[key].propThroughObstacle = bool(m.bytes[row + 609] & 8);
                if (!slot && r.kind == Kind::resident) {
                    out.bindings[key].residentThroughObstacle = bool(m.half(row + 138) & 4096);
                    out.bindings[key].residentReady = bool(m.half(row + 138) & 1024);
                    if (out.bindings[key].enabled)
                        out.bindings[key].motion = motion(row);
                }
                if (!slot)
                    slot = std::bit_cast<int32_t>(actor);
                if (actor >= count || !out.bindings[key].enabled ||
                    m.word(0x7b7b00 + 992 * actor + 284) != r.formation)
                    continue;
                auto &ids = out.bindings[key].actors;
                if (std::find(ids.begin(), ids.end(), actor) == ids.end())
                    ids.push_back(actor);
            }
        }
        for (unsigned j = 0; j < objects.size(); ++j) {
            auto &b = out.bindings[j];
            if (!b.enabled)
                b.dispatchSlot = -1;
            else if (!b.dispatchSlot)
                b.dispatchSlot = objects[j].kind == Kind::resident ? m.read<int32_t>(0x822d00 + 184) : -1;
            if (*b.dispatchSlot < -1 || *b.dispatchSlot >= int(count))
                b.dispatchSlot.reset();
        }
        return true;
    }

    bool fibers(Scripts &out) const {
        out.running.clear();
        auto size = m.word(vm + 1284);
        if (size > 320)
            return false;
        for (unsigned i = 0; i < 35 + size; ++i) {
            auto p = vm + (i < 35 ? 25608 + 72 * i : 2568 + 72 * (i - 35));
            if (!m.bytes[p + 5])
                continue;
            auto &f = out.running.emplace_back();
            f.kind = i < 32    ? Fiber::Kind::scene
                     : i == 32 ? Fiber::Kind::common
                     : i < 35  ? Fiber::Kind::interaction
                               : Fiber::Kind::object;
            f.index = i < 32 ? i : i == 32 ? 0 : i < 35 ? i - 33 : i - 35;
            f.wait = m.half(p);
            f.ignoreYield = m.bytes[p + 6] != 0;
            f.pc = m.word(p + 8);
            f.entry = m.word(p + 12);
            f.depth = m.bytes[p + 64];
            if (f.depth > f.stack.size() || !out.program().at(f.pc) || !out.program().entry(f.entry))
                return false;
            for (unsigned j = 0; j < f.depth; ++j) {
                f.stack[j] = m.word(p + 16 + j * 4);
                if (!out.program().at(f.stack[j]))
                    return false;
            }
        }
        return true;
    }

    bool topics(const View &v, TopicHistory &out) const {
        using Scope = TopicHistory::Scope;
        if (v.scene != Scene::world && v.scene != Scene::field)
            return false;
        auto mode = m.word(0x7b7810);
        if (!mode) {
            auto name = m.string(0x8271cc, 20, true);
            if (name.empty() || name != v.map)
                return false;
            out.map = name;
        } else if (mode == 1 || mode == 3 || mode == 4)
            out.scope = Scope::overworld;
        else
            return false;
        for (unsigned slot = 0; slot < 600; ++slot) {
            unsigned p = 0x91e190 + 14096 + 32 * slot;
            auto key = m.half(p + 2), who = m.half(p + 4);
            if (key == 65535 && who == 65535 && !m.bytes[p])
                continue;
            unsigned uses = m.half(p + 6);
            if (key > 32767 || (who != 65535 && who >= Rules::peopleCount) || uses > 3 || m.bytes[p] > 1 ||
                m.word(p + 8) != unsigned(slot < 300))
                return false;
            auto name = m.string(p + 12, 20, true);
            if (name.empty())
                return false;
            auto &r = out.records.emplace_back();
            r.slot = slot % 300;
            r.key = key;
            if (who != 65535)
                r.character = who;
            r.uses = uses;
            r.contextual = slot < 300;
            r.active = m.bytes[p] != 0;
            if (name == m.string(0x6e6fb8, 8, true))
                r.scope = Scope::shared;
            else if (name == m.string(0x6e6fb0, 8, true))
                r.scope = Scope::overworld;
            else
                r.map = name;
        }
        out.stamp = v.stamp;
        return true;
    }
    void conversation(Scripts &out) const {
        constexpr unsigned lists = 0x9355d0, stride = 1204;
        auto queued = m.word(lists), priority = m.word(lists + stride);
        if (queued > 300 || priority > 300) {
            out.conversation.reset();
            return;
        }
        if (!out.conversation)
            out.conversation.emplace();
        auto &talk = *out.conversation;
        talk.stamp = out.stamp;
        talk.refreshed = m.word(lists + 2408);
        talk.step = m.word(0x7b7824);
        talk.filterByParty = m.word(lists + 2412) != 0;
        talk.uses = m.word(lists + 2416);
        talk.contextual = m.bytes[lists + 2422] != 0;
        talk.options.clear();
        auto append = [&](unsigned base, unsigned count, bool contextual) {
            for (unsigned i = 0; i < count; ++i)
                talk.options.push_back({m.half(base + 6 + 4 * i), m.half(base + 4 + 4 * i), contextual});
        };
        append(lists + stride, priority, true);
        append(lists, queued, false);
    }

    std::optional<CameraCurve> curve(bool eye) const {
        constexpr unsigned base = 0x81b430;
        const unsigned p = base + (eye ? 800 : 624);
        CameraCurve c;
        c.count = m.word(p);
        if (!c.count || c.count > c.points.size() || m.bytes[p + 160] > 1)
            return {};
        c.mode = m.word(base + (eye ? 596 : 592));
        c.progress = m.read<float>(base + (eye ? 604 : 600));
        c.increment = m.read<float>(base + (eye ? 612 : 608));
        c.eased = m.bytes[base + 517];
        if (c.mode > (eye ? 3 : 2) || !std::isfinite(c.progress) || c.progress < 0 ||
            !std::isfinite(c.increment) || c.increment <= 0 || c.increment > 1)
            return {};
        auto readPoint = [&](unsigned a, auto &r) {
            r = m.read<CameraCurve::Point>(a);
            return std::all_of(r.begin(), r.end(), [](float x) { return std::isfinite(x); });
        };
        if (!readPoint(base + (eye ? 992 : 976), c.offset))
            return {};
        if (m.bytes[p + 160]) {
            CameraCurve::Point origin;
            if (!readPoint(p + 16, origin))
                return {};
            for (unsigned j = 0; j < 3; j++)
                c.offset[j] += origin[j];
        }
        for (unsigned j = 0; j < c.count; j++)
            if (!readPoint(p + 32 + 16 * j, c.points[j]))
                return {};
        return c;
    }

    bool read(const View &v, Scripts &out) const {
        if (v.scene != Scene::field && v.scene != Scene::world)
            return false;
        if (v.scene == Scene::field && (v.map.empty() || (!v.loading.empty() && v.loading != v.map)))
            return false;
        unsigned n = m.word(root + 220);
        if (n > 50 || !program(out) || !bind(out) || !fibers(out))
            return false;
        out.variables = m.read<decltype(out.variables)>(0x84d840);
        auto phase = m.word(0x70552c);
        out.phase.reset();
        if (phase < 4)
            out.phase = Clock::Phase(phase);
        out.selector = m.read<int16_t>(0x935f44);
        out.reply = m.bytes[root + 225];
        out.triggerPoint = v.scene == Scene::field ? point() : std::nullopt;
        out.conditions = conditions();
        CueReader cue{m};
        out.music = cue.music();
        out.atmosphere = cue.atmosphere();
        out.interludeMarked = m.bytes[0x94bf6a] != 0;
        out.focusTween = cue.focusTween();
        cue.visuals(out.markers, out.emitters);
        out.effects.clear();
        for (unsigned j = 0; j < 18; ++j)
            if (auto path = cue.path(j))
                out.effects.push_back(std::move(*path));
        for (auto id : out.tracks)
            out.conditions.trackReady[id] = trackReady(id, out.music);
        LandmarkReader{m}.read(out.landmarks, out.triggerPoint);
        out.cueReady.fill(std::nullopt);
        for (auto channel : out.cues)
            out.cueReady[channel] = cue.ready(channel);
        out.camera.reset();
        if (v.scene == Scene::field) {
            auto eye = m.read<std::array<float, 3>>(0x81b430);
            auto focus = m.read<std::array<float, 3>>(0x81b440);
            auto valid = [](float x) { return std::isfinite(x); };
            if (eye != focus && std::all_of(eye.begin(), eye.end(), valid) &&
                std::all_of(focus.begin(), focus.end(), valid))
                out.camera = FieldCamera{eye, focus, m.bytes[0x81b67d] != 0, m.bytes[0x81b67c] != 0};
        }
        if (out.camera) {
            if (out.camera->movingEye)
                out.camera->eyePath = curve(true);
            if (out.camera->movingFocus)
                out.camera->focusPath = curve(false);
        }
        out.ticking = m.bytes[vm + 28128] != 0;
        out.tuning = tuning();
        out.clockRunning = m.word(0x7041c8) != 0;
        out.alternateCamera = m.bytes[0x81b635] != 0;
        constexpr unsigned blend = 0x7ab9b8;
        auto delta = m.read<float>(blend + 8), level = m.read<float>(blend + 12);
        if (m.word(blend) <= 1 && std::isfinite(delta) && level >= 0 && level <= 128)
            out.screenBlend = Scripts::Blend{bool(m.word(blend)), m.word(blend + 4), delta, level};
        if (m.bytes[0x79b390] && m.word(0x79b39c) <= 1)
            out.souvenirMode = m.word(0x79b39c);
        if (auto phase = m.half(0x91e190 + 4652); phase && phase <= 4)
            out.creditsSection = m.half(0x91e190 + 4654);
        out.dialogue = {m.read<int32_t>(root + 204),   m.read<int32_t>(root + 208),
                        bool(m.word(root + 212)),      bool(m.word(root + 216)),
                        bool(m.bytes[root + 224] & 2), bool(m.bytes[root + 224] & 8),
                        bool(m.bytes[root + 230]),     m.bytes[root + 225]};
        out.queue.clear();
        for (unsigned i = 0; i < n; ++i)
            out.queue.push_back(m.word(root + 4 + i * 4));
        out.stamp = v.stamp;
        conversation(out);
        return true;
    }
};
} // namespace bianca::detail
