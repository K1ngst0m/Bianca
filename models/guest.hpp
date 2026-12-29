#pragma once
#include "pose.hpp"
#include "../gpu/gpu.hpp"

namespace ps2::gs::model {
extern "C" bool dq5_resident_pose(unsigned age, float *camera, float *matrices, float *lift, bool *world);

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

    bool prepare(const Mesh &asset, const Vertex *source) {
        float c[80], joints[21 * 16], lift;
        bool world;
        if (!dq5_resident_pose(stone ? 2 : age, c, joints, &lift, &world))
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
        // The world map scales the skeleton below its unscaled root.
        // Recover this before normalizing the animated axes.
        if (world) {
            const Vec axis = row(1, 0);
            const float scale = std::sqrt(axis.dot(axis));
            if (!(scale > .5f && scale < 2.f)) return false;
            pose.scale *= scale;
        }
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
        if (lift > 0) {
            // Turn the right shoulder into the arch and open the free
            // arm. Work in the moving frame of the dancers so the wrist
            // follows the forearm even as they travel across the floor.
            const Vec up = unit(view({0, 1, 0}));
            const Vec reach = (row(8, 3) - row(6, 3)) + (row(11, 3) - row(9, 3));
            const Vec front = unit(reach - up * up.dot(reach));
            const Vec side = unit(row(9, 3) - row(6, 3));
            auto swing = [&](unsigned k, Vec start, Vec target) {
                const Vec end = unit(start * (1.f - lift) + unit(target) * lift);
                const Vec axis = cross(start, end);
                const float d = 1.f + start.dot(end);
                if (d < .001f) return;
                auto turn = [&](Vec v) {
                    const Vec w = cross(axis, v);
                    return v + w + cross(axis, w) * (1.f / d);
                };
                r[k] = {turn(r[k].x), turn(r[k].y), turn(r[k].z)};
            };
            swing(2, up, up + front * .32f);
            swing(3, side, side * .42f + front * .87f + up * .44f);
            auto arm = [&](unsigned k, Vec target) {
                swing(k, unit(row(k + 1, 3) - row(k, 3)), target);
            };
            arm(9, front * .58f + up * .86f + side * .10f);
            arm(10, front * .78f + up * .78f - side * .30f);
            // Match the original leader in shoulder space. The elbow
            // goes back, but the forearm returns toward the waist.
            arm(6, side * -.42f - up * .76f - front * .49f);
            arm(7, side * -.56f - up * .12f + front * .82f);
            // The handhold starts palm up. Unwind the forearm around
            // its own axis as the hand opens, keeping the wrist in place.
            const Vec axis = unit(r[7] * (asset.pivot[8] - asset.pivot[7]));
            const float angle = 1.24f * lift;
            const float sine = std::sin(angle), cosine = std::cos(angle);
            auto roll = [&](Vec v) {
                return v * cosine + cross(axis, v) * sine + axis * (axis.dot(v) * (1.f - cosine));
            };
            r[7] = {roll(r[7].x), roll(r[7].y), roll(r[7].z)};
            // Keep the fingertips turned toward the partner as the elbow opens.
            r[8] = r[7];
            swing(8, front, front + side * .53f);
        }
        r[11] = r[10];
        // The original statue hides bent legs under a floor-length skirt.
        // The shorter dress exposes the shoes, and transferring that bend
        // to narrower hips crosses the ankles. Keep the rig's planted
        // stance in pelvis space for the statue, including when carried.
        if (stone)
            for (unsigned k = 12; k < 18; ++k)
                r[k] = r[1];
        Camera cam{};
        // On the globe, ground is tangent to the actor's local frame.
        cam.up = world ? r[0].y : unit(view({0, 1, 0}));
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
        if (!skin(pose, cam, projected, asset, stone)) return false;
        if (world && !asset.colors.empty()) {
            // Keep the painted shading and pick up the native time-of-day
            // tint from the first triangle of this actor's own draw.
            auto tint = [](unsigned sum) { return std::min(1.f, sum / (3.f * 128.f)); };
            const float red = tint(source[0].r + source[1].r + source[2].r);
            const float green = tint(source[0].g + source[1].g + source[2].g);
            const float blue = tint(source[0].b + source[1].b + source[2].b);
            for (auto &v : projected) {
                v.r = std::lround(v.r * red);
                v.g = std::lround(v.g * green);
                v.b = std::lround(v.b * blue);
            }
        }
        return true;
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
        if (!prepare(asset, s.queue)) {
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
