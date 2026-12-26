#pragma once

#include "pack.hpp"
#include "../gs.hpp"
#include <algorithm>

namespace ps2::gs::model {

inline Vec unit(Vec v) {
    float len = std::sqrt(v.dot(v));
    return len > 1e-6f ? v * (1 / len) : Vec{};
}

inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

struct Basis {
    Vec x, y, z;
    Vec operator*(Vec v) const { return x * v.x + y * v.y + z * v.z; }
};

struct Pose {
    Vec origin;
    float scale;
    std::array<Basis, 21> axes;
};

// Reconstruct camera space using the live field projection. Depth in the
// original packet is affine in reciprocal W. Fit both terms before skinning.
struct Camera {
    Vec up;
    float x, y, fx, fy, w;
    double slope, offset;
    float floor;
    unsigned char brightness;

    template <size_t N>
    bool restore(const float *c, const std::array<Vertex, N> &vertices, std::array<Vec, N> &out) {
        up = unit({c[4], c[5], -c[6]});
        x = c[76] * 16;
        y = c[77] * 16;
        fx = c[16] * c[32] * c[64] * 16;
        fy = c[21] * c[37] * c[69] * 16;
        w = c[27];
        if (!(fx > 0 && fy < 0 && w > 0 && up.dot(up) > 0.99f)) return false;
        double z = 0, q = 0, qq = 0, zq = 0, light = 0;
        floor = 1e30f;
        for (size_t i = 0; i < N; ++i) {
            const auto &g = vertices[i];
            Vec v{(g.x + .5f - x) / (fx * g.q), (g.y + .5f - y) / (fy * g.q), -1 / (w * g.q)};
            if (!std::isfinite(v.dot(v))) return false;
            out[i] = v;
            floor = std::min(floor, v.dot(up));
            z += g.z;
            q += g.q;
            qq += double(g.q) * g.q;
            zq += double(g.z) * g.q;
            light += g.r + g.g + g.b;
        }
        if (!(qq - q * q / N > 1e-14)) return false;
        slope = (zq - z * q / N) / (qq - q * q / N);
        offset = (z - slope * q) / N;
        brightness = static_cast<unsigned char>(std::min(255., light * 202 / (N * 3 * 128)));
        return std::isfinite(slope) && std::isfinite(offset);
    }
};

// The target adapter owns the landmark selection. Everything below works
// in the author's normalized rest space with the same 21 joint hierarchy.
inline bool skin(const Pose &pose, const Camera &cam, std::vector<Vertex> &out, const Mesh &rig = mesh,
                 bool stone = false) {
    constexpr int parent[] = {-1, 0, 1, 2, 3, 4, 3, 6, 7, 3, 9, 10, 1, 12, 13, 1, 15, 16, 3, 18, 1};
    auto &r = pose.axes;
    Vec shift[21];
    shift[0] = pose.origin;
    for (int i = 0; i < 21; ++i) {
        if (!(r[i].x.dot(r[i].x) > .99f && r[i].y.dot(r[i].y) > .99f && r[i].z.dot(r[i].z) > .99f)) return false;
        if (i == 0) continue;
        Vec pivot = rig.pivot[i] * pose.scale;
        shift[i] = shift[parent[i]] + r[parent[i]] * pivot - r[i] * pivot;
    }

    float bottom = 1e30f;
    out.resize(rig.points.size());
    for (size_t i = 0; i < out.size(); ++i) {
        const Point &in = rig.points[i];
        Vec p{}, n{};
        for (int j = 0; j < 4; ++j) {
            if (!in.weight[j]) continue;
            int k = int(in.joint[j]);
            p = p + (r[k] * (in.position * pose.scale) + shift[k]) * in.weight[j];
            n = n + (r[k] * in.normal) * in.weight[j];
        }
        bottom = std::min(bottom, p.dot(cam.up));
        auto &g = out[i];
        // Model materials use perspective STQ, leaving integer U free to
        // identify this vertex across poses, even on mirrored UV islands.
        g.u = static_cast<Word>(i);
        // Carry the camera-space normal through the interpolated color.
        n = unit(n) * 126 + Vec{128, 128, 128};
        g.r = static_cast<unsigned char>(n.x);
        g.g = static_cast<unsigned char>(n.y);
        g.b = static_cast<unsigned char>(n.z);
        if (!rig.colors.empty()) {
            auto color = rig.colors[i];
            g.r = color;
            g.g = color >> 8;
            g.b = color >> 16;
        }
        g.a = 128;
        // The statue has no fog. Use the spare interpolant for the
        // stone relief, keeping the original painted vertex tint intact.
        g.f = cam.brightness;
        if (stone) {
            Vec normal = (n - Vec{128, 128, 128}) * (1.f / 126);
            float light = std::clamp(normal.dot(Vec{-0.38f, 0.77f, 0.5f}), 0.f, 1.f);
            g.f = static_cast<unsigned char>(light * 255.f);
        }
        g.s = p.x;
        g.t = p.y;
        g.q = p.z;
    }
    for (size_t i = 0; i < out.size(); ++i) {
        auto &g = out[i];
        Vec p = Vec{g.s, g.t, g.q} + cam.up * (cam.floor - bottom);
        float q = -1 / (p.z * cam.w);
        float x = cam.x + cam.fx * q * p.x, y = cam.y + cam.fy * q * p.y;
        double z = cam.offset + q * cam.slope;
        if (!(q > 0 && q < 1e4f && x >= 0 && x <= 65535 && y >= 0 && y <= 65535 && z >= 0 && z <= 4294967295.))
            return false;
        g.x = Word(std::round(x));
        g.y = Word(std::round(y));
        g.z = Word(std::round(z));
        g.q = q;
        g.s = rig.points[i].u * q;
        g.t = rig.points[i].v * q;
    }
    return true;
}

} // namespace ps2::gs::model
