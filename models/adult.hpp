#pragma once

#include "pose.hpp"

namespace ps2::gs::model::adult {

// Regular field outfit. Indices identify opposing landmarks in the live
// triangle strip, never offsets into the replacement or the original disc.
constexpr size_t split = 366 * 3;
constexpr size_t total = split + 530 * 3;
// A companion can share the first triangle and be drawn immediately
// before this actor. Reject it on the second triangle, before overlap.
inline bool matches(size_t count, std::uint64_t hash) {
    switch (count) {
    case 3:
        return hash == 0xb4d31bf9f6c5fcefULL;
    case 6:
        return hash == 0x8effcbbfa68c9a6cULL;
    case split:
        return hash == 0xe77511115864d46cULL;
    default:
        return true;
    }
}
constexpr std::uint64_t signature = 0x5ef7e9052d4e4d3dULL;

inline Pose recover(const std::array<Vec, total> &v, const Camera &cam) {
    Pose pose{};
    auto &r = pose.axes;
    auto orient = [](Vec across, Vec up) {
        Vec y = unit(up), z = unit(cross(across, y));
        return Basis{cross(y, z), y, z};
    };
    // Head width gives a stable scale even when legs are bent.
    Vec width = v[2192] - v[1894];
    pose.scale = 3.f * std::sqrt(width.dot(width));
    pose.origin = (v[0] + v[5] + v[2] + v[1]) * .25f;
    pose.origin = pose.origin + cam.up * (cam.floor - pose.origin.dot(cam.up));
    r[0] = r[1] = r[20] = orient(v[775] - v[634], cam.up);
    r[2] = r[3] = r[4] = r[18] = r[19] = orient(v[977] - v[1001], v[256] - v[2000]);
    r[5] = orient(width, v[1836] - v[1307]);
    r[6] = orient(r[3].x, v[1538] - v[1541]);
    r[7] = r[8] = orient(r[3].x, v[1577] - v[2336]);
    r[9] = orient(r[3].x, v[1499] - v[1463]);
    r[10] = r[11] = orient(r[3].x, v[1513] - v[1714]);
    r[12] = orient(r[0].x, v[827] - v[830]);
    r[13] = orient(r[0].x, v[41] - v[391]);
    r[14] = orient(r[0].x, cross(v[668] - v[402], r[0].x));
    r[15] = orient(r[0].x, v[929] - v[941]);
    r[16] = orient(r[0].x, v[275] - v[323]);
    r[17] = orient(r[0].x, cross(v[536] - v[467], r[0].x));
    return pose;
}

} // namespace ps2::gs::model::adult
