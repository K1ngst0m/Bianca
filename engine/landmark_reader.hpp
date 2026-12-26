#pragma once
#include "landmarks.hpp"
#include "memory.hpp"

namespace bianca::detail {
struct LandmarkReader {
    Memory m;
    std::optional<std::string> destination(std::string_view marker) const {
        if (marker.size() < 4 || marker.front() != 's')
            return {};
        std::string gate;
        for (unsigned j = 0; j < 94; ++j) {
            auto p = 0x6c9fe0 + 54 * j;
            if (m.string(p + 24, 6, true) != marker.substr(0, 4))
                continue;
            gate = m.string(p + 12, 12, true);
            break;
        }
        if (gate.empty())
            return {};
        if (gate.size() >= 9) {
            gate.resize(10);
            gate[9] = 'a';
        }
        unsigned exits = 0;
        for (unsigned j = 0; j < 64; ++j) {
            auto p = 0x6c8a90 + 8 * j;
            if (m.string(p, 2) == marker.substr(1, 2)) {
                exits = m.word(p + 4);
                break;
            }
        }
        if (exits < 0x480000 || exits >= 0x700000 || exits % 4)
            return {};
        const char choices[] = {marker.size() > 5 ? marker[5] : char(0), 'e', 'w', 's', 'n'};
        for (auto c : choices) {
            std::string key = gate + '_';
            if (c)
                key += c;
            for (unsigned j = 0; j < 256; ++j) {
                unsigned p = exits + 52 * j, name = m.word(p), target = m.word(p + 4);
                if (!name)
                    break;
                if (name < 0x480000 || name >= 0x700000 || target < 0x480000 || target >= 0x700000)
                    return {};
                if (m.string(name, 32, true).starts_with(key)) {
                    auto map = m.string(target, 32, true);
                    if (map.empty())
                        return {};
                    return std::string(map);
                }
            }
        }
        return {};
    }
    std::optional<FieldBounds> bounds() const {
        constexpr unsigned root = 0x7aba50, exclusions = 0x7b50f0;
        auto count = m.word(root + 720), keys = m.word(exclusions);
        if (count > 10 || keys > 10)
            return {};
        FieldBounds result;
        result.firstPass = m.word(root + 724) & 1;
        result.motionMask = m.bytes[0x7b509c];
        result.formationMask = m.bytes[0x7b5097];
        result.formationBusy = m.word(0x7b5088) != 0;
        for (unsigned i = 0; i < count; ++i) {
            auto type = m.word(root + 640 + 4 * i);
            if (type < 1 || type > 2)
                return {};
            auto &q = result.surfaces.emplace_back();
            q.surface = Surface(type);
            q.mask = m.word(root + 680 + 4 * i);
            for (unsigned j = 0; j < 4; ++j) {
                q.vertices[j] = m.read<Landmark::Point>(root + i * 64 + j * 16);
                for (float x : q.vertices[j])
                    if (!std::isfinite(x))
                        return {};
            }
        }
        for (unsigned i = 0; i < keys; ++i) {
            auto key = m.string(exclusions + 4 + i * 16, 16, true);
            if (key.empty())
                return {};
            result.skipped.emplace_back(key);
        }
        return result;
    }
    void read(Landmarks &out, std::optional<Landmark::Point> position) const {
        out.bounds = bounds();
        out.contacts.clear();
        out.reference = position;
        out.complete = false;
        out.heading.reset();
        auto player = m.word(0x7b50a0);
        if (player >= 0x480000 && !(player & 3) && player <= m.bytes.size() - 288)
            out.heading = m.read<Landmark::Point>(player + 272);
        auto count = m.word(0x7abe00);
        if (count > 64)
            return;
        for (unsigned j = 0; j < count; ++j) {
            auto row = 0x7abe10 + 128 * j, ptr = m.word(row + 96);
            if (!ptr)
                continue;
            if (ptr < 0x480000 || ptr > m.bytes.size() - 64)
                return;
            auto label = m.string(ptr, 64, true);
            if (label.empty()) {
                if (m.bytes[ptr])
                    return;
                continue;
            }
            auto &entry = out.contacts.emplace_back();
            entry.label = label;
            entry.destination = destination(label);
            for (unsigned k = 0; k < 3; ++k) {
                auto &pos = entry.triangle[k];
                pos = m.read<Landmark::Point>(row + 32 + 16 * k);
                for (auto x : pos)
                    if (!std::isfinite(x))
                        return;
            }
        }
        out.complete = true;
    }
};
} // namespace bianca::detail
