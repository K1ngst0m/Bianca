#pragma once
#include "pose.hpp"
#include "../gpu/gpu.hpp"

namespace ps2::gs::model {
extern "C" bool dq5_resident_pose(unsigned age, float *camera, float *matrices);

struct Resident {
    int age = -1;
    bool stone = false;
    bool drawn = false;
    std::vector<Vertex> projected;

    void texture(const std::uint8_t *p, size_t n) {
        age = -1;
        drawn = false;
        stone = false;
        if (n != 1024 || (!daughter[0].target && !daughter[1].target))
            return;
        unsigned hash = 2166136261u;
        for (size_t i = 0; i < n; ++i)
            hash = (hash ^ p[i]) * 16777619u;
        // Only the private instance's palette can start a substitution.
        if (hash == 0x876f0d97u && daughter[0].target)
            age = 0;
        if ((hash == 0xec22502cu || hash == 0xb2066eb9u) && daughter[1].target) {
            stone = hash == 0xb2066eb9u;
            age = 1;
        }
    }

    bool prepare(const Mesh &asset) {
        float c[80], joints[21 * 16];
        if (!dq5_resident_pose(stone ? 2 : age, c, joints))
            return false;
        // The field uses a left-handed view. The author's bind pose faces
        // positive Z and the field's forward axis is negative Z.
        auto view = [&](Vec p) {
            return Vec{c[0] * p.x + c[4] * p.y + c[8] * p.z, c[1] * p.x + c[5] * p.y + c[9] * p.z,
                       -c[2] * p.x - c[6] * p.y - c[10] * p.z};
        };
        auto row = [&](unsigned k, unsigned j) {
            auto p = joints + 16 * k + 4 * j;
            return view({p[0], p[1], p[2]});
        };
        Pose pose{};
        pose.origin = row(0, 3) + Vec{c[12], c[13], -c[14]};
        pose.scale = age ? 17.1f : 14.25f;
        auto &r = pose.axes;
        for (unsigned k = 0; k < 21; ++k)
            r[k] = {unit(row(k, 0)), unit(row(k, 1)), unit(row(k, 2) * -1.f)};
        // The two source rigs bind their arms horizontally. Retarget the
        // directions relative to the actual arm rest pose in the new mesh.
        for (unsigned k : {6, 7, 9, 10}) {
            auto align = [](Vec down, Vec front) {
                Vec y = unit(down * -1.f);
                Vec x = unit(cross(y, front));
                return Basis{x, y, cross(x, y)};
            };
            auto from = align(asset.pivot[k + 1] - asset.pivot[k], {0, 0, 1});
            auto to = align(row(k + 1, 3) - row(k, 3), r[3].z);
            auto rotate = [&](float x, float y, float z) { return to * Vec{x, y, z}; };
            r[k] = {rotate(from.x.x, from.y.x, from.z.x), rotate(from.x.y, from.y.y, from.z.y),
                    rotate(from.x.z, from.y.z, from.z.z)};
        }
        r[8] = r[7];
        r[11] = r[10];
        // The original statue hides bent legs under a floor-length skirt.
        // The shorter dress exposes the shoes, and transferring that bend
        // to narrower hips crosses the ankles. Keep the rig's planted
        // stance in pelvis space for the statue, including when carried.
        if (stone)
            for (unsigned k = 12; k < 18; ++k)
                r[k] = r[1];
        Camera cam{};
        cam.up = unit(view({0, 1, 0}));
        cam.x = c[76] * 16;
        cam.y = c[77] * 16;
        cam.fx = c[16] * c[32] * c[64] * 16;
        cam.fy = c[21] * c[37] * c[69] * 16;
        cam.w = c[27];
        if (!(cam.w > 0 && cam.fx > 0 && cam.fy < 0))
            return false;
        cam.slope = double(c[30]) * c[74];
        cam.offset = c[78] + double(c[74]) * c[26] / c[27];
        cam.floor = pose.origin.dot(cam.up);
        cam.brightness = 255;
        return skin(pose, cam, projected, asset, stone);
    }

    bool draw(const State &s, int path) {
        if (age < 0 || path != 1 || (s.prim & 7) != 4)
            return false;
        auto attr = (s.prmodecont & 1) ? s.prim : s.prmode;
        if ((attr & 0x3f8) != 0x238 || ((s.ctx[1].tex0 >> 20) & 0x3fff) != 0x1dd3)
            return false;
        if (drawn)
            return true;
        auto &asset = daughter[age];
        if (!prepare(asset)) {
            age = -1;
            return false;
        }
        State state = s;
        state.prim = 3 | 8 | 512;
        state.prmodecont = 1;
        ++g_setup_generation;
        for (auto f : asset.faces) {
            Vertex tri[] = {projected[f.a], projected[f.b], projected[f.c]};
            gpu::draw(state, tri, 3, stone ? 7 : 5 + age);
        }
        ++g_setup_generation;
        static bool reported[3]{};
        int form = stone ? 2 : age;
        if (!reported[form]) {
            std::fprintf(stderr, "[model] replaced Debora (%s)\n", stone ? "stone" : age ? "adult" : "young");
            reported[form] = true;
        }
        drawn = true;
        return true;
    }
};
} // namespace ps2::gs::model
