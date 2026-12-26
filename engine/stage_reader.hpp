#pragma once
#include "stage.hpp"
#include "field_reader.hpp"
#include "memory.hpp"

namespace bianca::detail {
inline std::string_view actorAsset(Memory m, unsigned model) {
    if (model > 320)
        return {};
    auto p = m.word(0x6e0ff0 + model * 4);
    if (p < 0x6e0770 || p >= 0x6e0ff0)
        return {};
    auto name = m.string(p, std::min(24u, 0x6e0ff0 - p), true);
    for (auto c : name)
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') && c != '_')
            return {};
    return name;
}
inline std::optional<ActorPlayback> playback(Memory m, unsigned node) {
    auto valid = [&](unsigned p) { return p >= 0x480000 && p <= m.bytes.size() - 52 && !(p & 3); };
    auto tracks = m.word(node + 408), clip = m.word(node + 444);
    if (tracks > 8 || (clip && !valid(clip)))
        return {};
    auto limit = clip ? m.word(clip + 48) : 0u;
    auto position = tracks ? unsigned(m.half(node + 466)) : 0u;
    uint32_t total = 0;
    for (unsigned i = 0; i < tracks; ++i) {
        auto track = m.word(node + 412 + i * 4);
        if (!valid(track))
            return {};
        total += m.word(track + 28);
    }
    return ActorPlayback{position, limit, tracks, total != 0};
}
inline void readBody(Memory m, unsigned p, Choreography &a) {
    auto type = m.word(p + 284), index = m.word(p + 296);
    bool prop = type == 10 || type == 14;
    auto node = m.word(p - 640);
    if (index >= 256 || node != (prop ? 0x955360 + 608 * index : 0x9363a0 + 656 * index))
        return;
    a.playback = playback(m, node);
    if (m.bytes[node + 517] && m.bytes[node + 518] <= 7)
        a.modelChannel = m.bytes[node + 518];
    a.animationHeld = bool(m.half(node + 468) & 1);
    if (auto rate = m.read<float>(node + 504); std::isfinite(rate))
        a.playbackRate = rate;
    auto alpha = m.read<float>(node + 496);
    if (alpha >= 0 && alpha <= 1)
        a.opacity = alpha;
    a.visible = prop ? m.half(node - 14) != 0 : bool(m.half(node - 10) & 2);
    if (index < 32 && type == 11 && *a.visible && a.opacity) {
        float coverage = m.read<float>(node + 500);
        if (coverage >= 0 && coverage <= 1 && coverage + alpha == 1)
            a.residentCoverage = coverage;
    }
    if (index < 32 && type == 10)
        a.propClock = m.word(node + 464);
    auto pos = m.pose(node + 96);
    if (!pos.valid)
        return;
    a.origin = pos.xyz;
    unsigned body = m.half(0x7fb580 + 2 * a.actor);
    constexpr unsigned base = 0x8e4290;
    a.noBody = body == 65535;
    if (body >= 200 || m.word(base + 2848 + 4 * body) != node + 48)
        return;
    if (body < 100)
        a.bodyMode = m.bytes[base + 3748 + body];
    auto profile = m.bytes[base + 3648 + body];
    if (profile < 4)
        a.size = m.read<std::array<float, 3>>(0x6e5110 + 12 * profile);
}
inline ModelCues modelCues(Memory m, unsigned n) {
    ModelCues out;
    auto good = [](std::array<float, 3> xyz) {
        return std::all_of(xyz.begin(), xyz.end(), [](float x) { return std::isfinite(x); });
    };
    constexpr unsigned spin = 0x9940a0, tint = 0x994d90, attached = 0x7b7880 + 0x40000, prop = 0x9945c0;
    if (auto a = m.word(spin); a < n) {
        float rate = m.read<float>(spin + 12), angle = m.read<float>(spin + 20);
        if (rate > 0 && std::isfinite(rate) && std::isfinite(angle))
            out.turn = ModelCues::Turn{a, m.word(spin + 8) != 0, rate, angle};
    }
    for (unsigned i = 0; i < 8; ++i) {
        auto p = tint + 4 * i;
        auto actor = m.word(p);
        if (actor >= n)
            continue;
        auto ticks = m.word(p + 32);
        if (ticks > 65535)
            continue;
        auto now = m.read<std::array<float, 3>>(tint + 288 + 16 * i);
        auto goal = m.read<std::array<float, 3>>(tint + 160 + 16 * i);
        auto level = m.read<float>(p + 96), target = m.read<float>(p + 128);
        if (good(now) && good(goal) && std::isfinite(level) && std::isfinite(target))
            out.tints.push_back({actor, ticks, now, goal, level, target});
    }
    auto count = m.word(attached + 17912);
    if (count <= 10)
        for (unsigned i = 0; i < count; ++i) {
            auto actor = m.word(attached + 17916 + 4 * i);
            auto offset = m.read<std::array<float, 3>>(attached + 18000 + 16 * i);
            if (actor < n && good(offset))
                out.attachments.push_back({actor, offset});
        }
    count = m.word(prop);
    if (count <= 10)
        for (unsigned i = 0; i < count; ++i) {
            auto p = prop + 192 * i;
            auto actor = m.word(p + 224);
            auto step = m.read<float>(p + 68);
            if (actor < n && std::isfinite(step))
                out.contacts.push_back({m.word(p + 220), actor, step});
        }
    return out;
}
inline bool readStage(Memory m, const View &v, Stage &out, bool displaying = false) {
    if (v.scene != Scene::field && v.scene != Scene::world)
        return false;
    if (v.scene == Scene::field) {
        if (v.map.empty())
            return false;
        // A destination can be queued long before the current scene
        // releases its actors. Only presentation may use this old cast.
        if (!v.loading.empty() && v.loading != v.map &&
            (!displaying || !v.display.camera || !attached(m, 0x7b7b00, v.scene)))
            return false;
    }
    auto n = m.word(0x7fb7b8);
    unsigned size = m.bytes[0x8e5600];
    if (!n || n > 256 || size > 9)
        return false;
    out.cues = modelCues(m, n);
    out.cast.reset();
    if (size) {
        Cast cast;
        cast.slots.reserve(size);
        auto flag = [&](unsigned bit) { return bool(m.bytes[0x84ca80 + bit / 8] & (1u << (bit % 8))); };
        cast.wardrobe = {flag(6)   ? Era::secondGeneration
                         : flag(5) ? Era::adulthood
                                   : Era::childhood,
                         flag(22), flag(3), flag(4), flag(206)};
        cast.withWagon = m.fieldWagon();
        for (unsigned j = 0; j < size; ++j) {
            int id = m.read<int16_t>(j ? 0x7fbd96 + j * 2 : 0x7fb7dc);
            if (id < -1 || id >= int(n))
                break;
            cast.slots.push_back({m.word(0x8e5604 + 4 * j), id});
        }
        if (cast.slots.size() == size)
            out.cast = std::move(cast);
    }
    out.links.clear();
    constexpr unsigned root = 0x7b7880 + 0x40000;
    const auto linkCount = m.word(root + 17344);
    if (linkCount <= 20)
        for (unsigned j = 0; j < linkCount; ++j) {
            auto p = root + 17348 + j * 16;
            unsigned src = m.word(p), dst = m.word(p + 4);
            auto x = m.read<float>(p + 8), y = m.read<float>(p + 12);
            if (src < n && dst < n && std::isfinite(x) && std::isfinite(y))
                out.links.push_back({src, dst, x, y});
        }
    auto forwardMask = m.word(root + 17668);
    out.actors.clear();
    out.actors.reserve(n);
    std::array<bool, 256> effects{};
    const auto count = m.word(0x9945c0);
    if (count <= effects.size()) {
        for (unsigned j = 0; j < count; ++j) {
            unsigned slot = m.word(0x9945c0 + 224 + 192 * j);
            if (slot < n)
                effects[slot] = true;
        }
    }
    for (unsigned i = 0; i < n; ++i) {
        unsigned p = 0x7b7b00 + i * 992;
        auto &a = out.actors.emplace_back();
        a.actor = i;
        a.model = m.word(p + 288);
        a.animation = m.word(p + 292);
        a.task = m.word(p + 332);
        const unsigned behavior = m.word(p + 324);
        a.preserveHeading = behavior & 0x1000000;
        for (unsigned k = 0; k < 4; ++k)
            if ((forwardMask & (1u << k)) && m.word(root + 17672 + 4 * k) == i)
                a.forwardMotion = true;
        a.scriptedAnimation = behavior & 32;
        a.manualLook = behavior & 4096;
        a.fixedFacing = behavior & 16;
        a.animationGate = m.bytes[p + 345] & 4;
        a.animationAllowed = (m.bytes[p + 345] == 31 && m.bytes[0x704acc]) || (behavior & 8192);
        a.animationPending = behavior & 8;
        a.groundProjection = !(behavior & 2048);
        auto target = m.word(p + 300);
        if ((behavior & 64) && target < n)
            a.watching = target;
        unsigned flags = a.task, base = p - 640;
        a.extraAnimationSteps = m.bytes[base + 987];
        a.transformSpace = m.bytes[base + 986];
        if (flags & 7168)
            a.effectTicks = m.word(base + 24);
        a.turnTiming = m.read<int16_t>(base + 982);
        a.turnRate = m.read<float>(base + 16);
        if (flags & 256) {
            float end = m.read<float>(base + 52), delta = m.read<float>(base + 56);
            if (end >= 0 && end <= 1 && std::isfinite(delta) && delta >= 0)
                a.fade = Choreography::Fade{end, delta};
        }
        if (flags & 16) {
            float yaw = m.read<float>(base + 36), delta = m.read<float>(base + 28);
            if (std::isfinite(yaw) && std::isfinite(delta))
                a.spin = Choreography::Spin{yaw, delta, m.word(base + 40)};
        }
        if (count <= effects.size())
            a.effectActive = effects[i];
        readBody(m, p, a);
        auto slot = m.word(p + 284);
        if (slot < size && m.half(slot ? 0x7fbd96 + slot * 2 : 0x7fb7dc) == i) {
            a.formation = slot;
            a.formationModel = m.word(0x8e5604 + 4 * slot);
        }
        // Props have a separate namespace even where IDs happen to overlap.
        a.prop = slot == 10 || slot == 14;
        a.moving = m.bytes[p + 348] != 0;
        a.secondary = m.bytes[p + 349] != 0;
        a.waitsForBoth = (a.task & 8) != 0;
        if (a.prop)
            continue;
        a.asset = actorAsset(m, a.model);
        if (!a.moving)
            continue;
        auto count = m.word(p + 280);
        a.waypoint = m.word(p + 272);
        if (count > 18 || a.waypoint >= count)
            continue;
        for (unsigned j = 0; j < count; ++j) {
            auto q = m.read<std::array<float, 4>>(p - 288 + j * 16);
            if (q[3] != 1 || !std::all_of(q.begin(), q.end(), [](float f) { return std::isfinite(f); })) {
                a.route.clear();
                break;
            }
            auto rot = m.read<std::array<float, 3>>(base + 64 + 16 * j);
            if (!std::all_of(rot.begin(), rot.end(), [](float angle) { return std::isfinite(angle); })) {
                a.route.clear();
                break;
            }
            a.poses.push_back({rot, m.read<int16_t>(base + 768 + 2 * j), m.read<int16_t>(base + 804 + 2 * j),
                               m.read<int16_t>(base + 840 + 2 * j), m.half(base + 876 + 2 * j)});
            a.route.push_back({q[0], q[1], q[2]});
        }
        if (a.route.empty())
            a.poses.clear();
    }
    out.wagon = size >= 3 && m.word(0x8e5608) == 62 && m.word(0x8e560c) == 61;
    out.stamp = v.stamp;
    return true;
}
} // namespace bianca::detail
