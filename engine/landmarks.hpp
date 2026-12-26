#pragma once
#include "program.hpp"
#include "geometry.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace bianca {
// These triangles are live contacts. A label can include a suffix, and a
// script always uses the first matching contact in dispatch order.
struct Landmark {
    using Point = std::array<float, 3>;
    std::string label;
    std::array<Point, 3> triangle{};
    std::optional<std::string> destination;

    static Point offset(const Point &a, const Point &b, float scale = -1) {
        return {a[0] + scale * b[0], a[1] + scale * b[1], a[2] + scale * b[2]};
    }
    static float dot(const Point &a, const Point &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    // Minimize squared distance over the triangle interior and its edges.
    // A collapsed contact still has a well-defined nearest point.
    float distance(const Point &p) const {
        auto a = offset(triangle[1], triangle[0]), b = offset(triangle[2], triangle[0]);
        auto q = offset(p, triangle[0]);
        float aa = dot(a, a), ab = dot(a, b), bb = dot(b, b), aq = dot(a, q), bq = dot(b, q);
        float det = aa * bb - ab * ab, u = aq * bb - bq * ab, v = bq * aa - aq * ab;
        if (det > 0 && u >= 0 && v >= 0 && u + v <= det) {
            auto d = offset(offset(q, a, -u / det), b, -v / det);
            return std::sqrt(dot(d, d));
        }
        float best = dot(q, q);
        for (unsigned i = 0; i < 3; ++i) {
            auto e = offset(triangle[(i + 1) % 3], triangle[i]), r = offset(p, triangle[i]);
            float len = dot(e, e);
            if (len > 0)
                r = offset(r, e, -std::clamp(dot(e, r) / len, 0.f, 1.f));
            best = std::min(best, dot(r, r));
        }
        return std::sqrt(best);
    }
};

// A contact is a result of a query. These extra surfaces are inputs
// to that query. Keep them apart from map groups and moving props.
struct FieldQuad {
    std::array<Landmark::Point, 4> vertices{};
    Surface surface = Surface::wall;
    unsigned mask = 3;
    bool submitted(unsigned request) const { return (request & mask) != 0; }
};
struct BoundaryEvent {
    enum class Kind { add, clear, skipExit, resetExits, moveGroup, permitParty, restrictParty };
    Kind kind;
    std::optional<FieldQuad> quad{};
    std::string label{};
    std::optional<Landmark::Point> translation{};
    static std::optional<BoundaryEvent> read(const Instruction &i) {
        using K = Kind;
        switch (i.opcode) {
        case 238:
            return BoundaryEvent{K::permitParty};
        case 239:
            return BoundaryEvent{K::restrictParty};
        case 78:
            return BoundaryEvent{K::resetExits};
        case 273:
            return BoundaryEvent{K::clear};
        case 209:
            if (i.literal.empty() || i.literal.size() >= 16)
                return {};
            return BoundaryEvent{K::skipExit, {}, i.literal};
        case 254: {
            if (i.literal.empty() || i.literal.size() >= 20)
                return {};
            BoundaryEvent e{K::moveGroup, {}, i.literal};
            auto &p = e.translation.emplace();
            for (unsigned j = 0; j < 3; ++j) {
                auto x = i.scalar(1 + j);
                if (!x || !std::isfinite(*x))
                    return {};
                p[j] = *x;
            }
            return e;
        }
        case 272: {
            BoundaryEvent e{K::add};
            auto &q = e.quad.emplace();
            q.surface = i.operands[12] ? Surface::floor : Surface::wall;
            for (unsigned j = 0; j < 12; ++j) {
                auto x = i.scalar(j);
                if (!x || !std::isfinite(*x))
                    return {};
                q.vertices[j / 3][j % 3] = *x;
            }
            return e;
        }
        default:
            return {};
        }
    }
};
struct FieldBounds {
    std::vector<FieldQuad> surfaces;
    std::vector<std::string> skipped;
    bool firstPass{};
    unsigned formationMask{}, motionMask{};
    bool formationBusy{};
    bool formationGate() const { return formationMask == 31 && !formationBusy; }
    bool allowsExit(std::string_view label) const {
        for (auto &key : skipped)
            if (label.find(key) != label.npos)
                return false;
        return true;
    }
    // Predict a single list edit without touching game memory. Resetting
    // the exit list needs map defaults. A group move needs the map mesh.
    bool apply(const BoundaryEvent &e) {
        using K = BoundaryEvent::Kind;
        switch (e.kind) {
        case K::clear:
            surfaces.clear();
            firstPass = true;
            return true;
        case K::add:
            if (!e.quad || surfaces.size() >= 10)
                return false;
            surfaces.push_back(*e.quad);
            return true;
        case K::skipExit:
            if (e.label.empty() || e.label.size() >= 16 || skipped.size() >= 10)
                return false;
            skipped.push_back(e.label);
            return true;
        case K::permitParty:
            formationMask |= 2;
            motionMask |= 2;
            return true;
        case K::restrictParty:
            formationMask &= ~2u;
            motionMask &= ~2u;
            return true;
        default:
            return false;
        }
    }
};
struct Landmarks {
    std::optional<FieldBounds> bounds;
    std::vector<Landmark> contacts;
    std::optional<Landmark::Point> reference, heading;
    bool complete{};
    std::optional<bool> test(const Instruction &i) const {
        if (!complete || i.literal.empty() || (i.opcode != 274 && i.opcode != 298 && i.opcode != 251))
            return {};
        auto key = i.literal;
        for (auto &c : key)
            if (c >= 'A' && c <= 'Z')
                c += 32;
        for (const auto &x : contacts) {
            if (i.opcode == 251) {
                if (x.destination && x.destination->substr(0, 2) == key.substr(0, 2))
                    return true;
                continue;
            }
            if (x.label.find(key) == std::string::npos)
                continue;
            if (i.opcode == 298)
                return true;
            if (!reference || !heading)
                return {};
            float length = std::sqrt(Landmark::dot(*heading, *heading));
            if (!(length > 0) || !std::isfinite(length))
                return {};
            auto step = Landmark::offset(*reference, *heading, 1.f / length);
            auto before = x.distance(*reference), after = x.distance(step);
            if (!std::isfinite(before) || !std::isfinite(after))
                return {};
            return after < before;
        }
        return false;
    }
};
} // namespace bianca
