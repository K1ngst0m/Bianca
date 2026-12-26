#pragma once
#include "session.hpp"
#include <vector>

namespace bianca {
// Map data belongs to the caller. Point indices are local to each group.
// A fourth index of 0xffff denotes a triangle. Preserve both native link
// fields for interaction lookup. A link alone does not imply a usable exit.
struct Face {
    std::array<uint16_t, 4> indices;
    std::array<uint16_t, 2> flags;
    std::array<uint16_t, 2> links;
};
using Vector = std::array<float, 4>;
struct Transform {
    Vector position, previous, rotation, scale;
};
enum class Surface : uint32_t { prop, wall, floor };
struct Group {
    Surface kind;
    std::array<char, 16> label;
    uint32_t flags, firstPoint, points, firstFace, faces;
    Transform transform;
    bool enabled() const { return kind != Surface::prop || (flags & 0x101) == 0x101; }
};

struct Collision {
    Stamp stamp{};
    std::array<char, 16> map{};
    std::vector<Group> groups;
    std::vector<Vector> points;
    std::vector<Face> faces;
    void clear() {
        stamp = {};
        map = {};
        groups.clear();
        points.clear();
        faces.clear();
    }
};
} // namespace bianca
