#pragma once
#include "memory.hpp"
#include "signals.hpp"

namespace bianca::detail {
// A cue can have several tracks and each track owns a slice of a
// linked list. The branch waits for all enabled components in the slice.
struct CueReader {
    Memory m;
    std::optional<unsigned> markerResource(unsigned node) const {
        auto table = m.word(0x705600);
        auto asset = m.word(node + 544);
        auto valid = [&](unsigned p) { return p >= 0x10000 && p <= m.bytes.size() - 24; };
        if (!valid(table) || !valid(asset) || m.word(table + 8))
            return {};
        auto count = m.word(table);
        if (count > 256 || count > (m.bytes.size() - table - 16) / 8)
            return {};
        auto part = [&](unsigned p, unsigned i) {
            auto offset = m.word(p + 16 + i * 8) & ~3u;
            return offset && offset <= m.bytes.size() - p ? p + offset : 0u;
        };
        for (unsigned j = 0; j < count; ++j) {
            unsigned group = part(table, j);
            if (valid(group) && m.word(group) && !m.word(group + 8) && part(group, 0) == asset)
                return j;
        }
        return {};
    }
    void visuals(std::vector<FieldMarker> &marks, std::vector<Emitter> &effects) const {
        marks.clear();
        effects.clear();
        auto point = [&](unsigned p) -> std::optional<CueTransform::Point> {
            auto v = m.read<CueTransform::Point>(p);
            for (auto x : v)
                if (!std::isfinite(x))
                    return {};
            return v;
        };
        for (unsigned j = 0; j < 10; ++j) {
            auto entry = 0x84da3c + 8 * j;
            auto index = m.word(entry + 4);
            if (index >= 80 || m.half(entry) >= 32768)
                continue;
            auto node = 0x995440 + index * 592;
            if (!(m.half(node + 2) & 2))
                continue;
            auto pos = point(node + 112);
            if (pos)
                marks.push_back({j, m.half(entry), index, markerResource(node), *pos});
        }
        constexpr unsigned root = 0x84da90;
        for (unsigned j = 0; j < 16; ++j) {
            auto entry = root + 8 * j;
            auto index = m.word(entry + 4);
            if (index >= 20 || m.half(entry) >= 32768 || !m.word(0x98e1b0 + 4 * index))
                continue;
            auto target = m.word(root + 128 + 4 * j);
            Emitter active{j, m.half(entry), index, target != 0};
            if (target) {
                active.offset = point(root + 192 + 16 * j);
                auto count = m.word(0x7fb7b8);
                for (unsigned k = 0; k < count && count <= 256; ++k) {
                    if (m.word(0x7b7880 + 992 * k) != target)
                        continue;
                    if (active.actor) {
                        active.actor.reset();
                        break;
                    }
                    active.actor = k;
                }
            }
            effects.push_back(active);
        }
    }
    Atmosphere atmosphere() const {
        Atmosphere a;
        auto power = m.read<float>(0x7055c8), decay = m.read<float>(0x7055cc);
        if (std::isfinite(power) && std::isfinite(decay))
            a.light = Atmosphere::Light{power, decay};
        constexpr unsigned gp = 0x70c070, seq = 0x98e200;
        if (m.bytes[seq] && m.half(seq + 4) <= 2580 && m.half(seq + 6) <= 100)
            a.seasons = Atmosphere::Seasons{m.half(seq + 4), m.half(seq + 6), bool(m.bytes[seq + 2])};
        a.enabled = m.bytes[gp - 29548] != 0;
        a.queued = m.bytes[gp - 29512] != 0;
        a.sourceActive = m.bytes[gp - 29544] != 0;
        a.poolActive = m.bytes[0x98e110] != 0;
        if (m.bytes[gp - 29528] <= 5)
            a.preset = m.bytes[gp - 29528];
        if (m.bytes[gp - 29536])
            a.timed = int8_t(m.bytes[gp - 29532]);
        for (unsigned j = 0; j < 4; ++j) {
            auto p = 0x97b3f0 + 304 * j;
            auto type = m.word(p + 16);
            if (type >= 14 || !m.word(p + 68))
                continue;
            auto xyz = m.read<std::array<float, 3>>(p + 48);
            if (std::all_of(xyz.begin(), xyz.end(), [](float x) { return std::isfinite(x); }))
                a.channels[j] = Atmosphere::Channel{type, xyz, m.bytes[p] != 0};
        }
        return a;
    }
    std::optional<FocusTween> focusTween() const {
        constexpr unsigned p = 0x98e150;
        if (!m.bytes[p])
            return {};
        FocusTween f;
        f.entering = m.bytes[p + 1] != 0;
        f.remaining = m.read<int32_t>(p + 4);
        f.radiusStep = m.read<float>(p + 8);
        f.intensityStep = m.read<float>(p + 12);
        f.radius = m.read<float>(p + 16);
        f.intensity = m.read<float>(p + 20);
        if (f.remaining < 0 || f.remaining > 40 || !std::isfinite(f.radiusStep) ||
            !std::isfinite(f.intensityStep) || !std::isfinite(f.radius) || !std::isfinite(f.intensity))
            return {};
        for (unsigned j = 0; j < 2; ++j)
            for (unsigned k = 0; k < 3; ++k) {
                auto x = m.read<float>(p + 48 + 16 * j + 4 * k);
                if (!std::isfinite(x))
                    return {};
                f.points[j][k] = x;
            }
        return f;
    }
    TrackState music() const {
        TrackState t;
        t.effectPending = m.bytes[0x7adffc] != 0;
        auto track = [&](unsigned p) -> std::optional<unsigned> {
            auto v = m.word(p);
            if (v < 10240 - 9500)
                return v;
            return {};
        };
        for (unsigned j = 0; j < t.tracks.size(); ++j)
            t.tracks[j] = track(0x6d1960 + 4 * j);
        t.selected = track(0x704240);
        t.saved = track(0x7057c8);
        if (m.word(0x704aec) && m.word(0x818bf4) == 20480)
            t.playing = track(0x818bd0);
        return t;
    }
    std::optional<EffectPath> path(unsigned channel) const {
        constexpr unsigned root = 0x7fbf70;
        if (channel >= 18)
            return {};
        unsigned count = m.bytes[root + channel];
        if (!count || count > 10)
            return {};
        EffectPath p;
        p.channel = channel;
        p.current = m.bytes[root + 18 + channel];
        p.elapsed = m.half(root + 396 + 2 * channel);
        p.loop = m.bytes[root + 612 + channel] != 0;
        p.channelFlag = m.bytes[0x728420 + 128 * channel + 126] != 0;
        p.steps.reserve(count);
        for (unsigned j = 0; j < count; ++j) {
            unsigned k = 10 * channel + j;
            auto &s = p.steps.emplace_back();
            s.duration = m.half(root + 36 + 2 * k);
            s.mode = m.bytes[root + 432 + k];
            unsigned a = root + 16 * k;
            s.position = m.read<CueTransform::Point>(a + 736);
            s.radians = m.read<CueTransform::Point>(a + 3616);
            s.scale = m.read<CueTransform::Point>(a + 6496);
            for (auto point : {s.position, s.radians, s.scale})
                for (float v : point)
                    if (!std::isfinite(v))
                        return {};
        }
        return p;
    }
    bool valid(unsigned p, unsigned n) const {
        return p >= 0x480000 && !(p & 3) && n <= m.bytes.size() && p <= m.bytes.size() - n;
    }
    std::optional<bool> finished(unsigned p) const {
        if (!valid(p, 476))
            return {};
        if ((m.half(p + 402) & 5) == 1)
            return false;
        struct Group {
            unsigned offset, stride, flag, mode;
        };
        constexpr Group groups[]{
            {4, 44, 30, 6}, {28, 20, 10, 3}, {16, 64, 54, 3}, {52, 12, 6, 3}, {40, 16, 10, 3}};
        for (auto g : groups) {
            unsigned header = p + 416 + g.offset, rows = m.word(header), n = m.word(header + 4);
            if (n > 1024 || (n && !valid(rows, n * g.stride)))
                return {};
            for (unsigned i = 0; i < n; ++i) {
                unsigned component = rows + i * g.stride;
                if (!(m.half(component + g.flag) & 1))
                    continue;
                auto def = m.word(component);
                if (def && !valid(def, 8))
                    return {};
                if (!def || !(m.bytes[def + g.mode] & 2))
                    return false;
            }
        }
        return true;
    }
    std::optional<bool> ready(unsigned channel) const {
        if (channel >= 64)
            return {};
        constexpr unsigned bank = 0x72b7d4;
        unsigned index = m.bytes[bank + 28 + channel];
        if (index >= 6)
            return {};
        auto owner = m.word(bank + 4 + index * 4);
        if (!owner)
            return true;
        if (!valid(owner, 964))
            return {};
        auto tracks = m.word(owner + 960);
        if (tracks > 10)
            return {};
        for (unsigned j = 0; j < tracks; ++j) {
            auto track = owner + j * 96, def = m.word(track + 68);
            if (!def)
                continue;
            if (!valid(def, 44))
                return {};
            auto table = m.word(def + 40);
            if (!valid(table, (channel + 1) * 8))
                return {};
            auto entry = table + channel * 8;
            unsigned count = m.word(entry), first = m.word(entry + 4);
            if (!count)
                continue;
            if (first > 1024 || count > 1024 - first)
                return {};
            auto link = m.word(track + 80);
            for (unsigned k = 0; k < first + count; ++k) {
                if (!valid(link, 8))
                    return {};
                if (k >= first) {
                    auto done = finished(m.word(link + 4));
                    if (!done || !*done)
                        return done;
                }
                link = m.word(link);
            }
        }
        return true;
    }
};
} // namespace bianca::detail
