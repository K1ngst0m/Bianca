#pragma once

// DQ5 changes draw pages at 30 Hz. Rasterize intermediate poses on private
// colour/depth surfaces, without advancing the EE, pad, events or sound clock.
#include "journal.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace ps2::gs::gpu::motion {
using U = std::uint32_t;
inline bool enabled() {
    static const bool on = os::env("PS2_GPU_HW") != "1" && (journey::playing || os::env("DQ5_FPS") != "30");
    return on;
}
inline bool trace() {
    static const bool on = os::env("DQ5_SAMPLE_LOG") == "1";
    return on;
}

// The game submits the scene built with the preceding view. Latch a copy
// on the game thread and pair it with a draw page, never a presentation.
struct Camera {
    U id{};
    float view[16]{}, cx{}, cy{}, fx{}, fy{}, w{}, slope{}, offset{};
    void read(U source, const float *c) {
        id = 0;
        if (!source) return;
        for (int i = 0; i < 80; ++i)
            if (!std::isfinite(c[i])) return;
        std::copy_n(c, 16, view);
        cx = c[76] * 16;
        cy = c[77] * 16;
        fx = c[16] * c[32] * c[64] * 16;
        fy = c[21] * c[37] * c[69] * 16;
        w = c[27];
        slope = c[74] * c[30];
        if (!(fx > 1 && fy < -1 && w > 0 && slope > 0)) return;
        offset = float(double(c[78]) + double(c[74]) * c[26] / w);
        id = source;
    }
};
struct Orbit {
    Camera last{}, now{};
    float m[4][3]{};
    bool active{};
    // A still camera can still have moving actors. A projection change,
    // however, invalidates even local matches between identical UVs.
    bool advance(const Camera &next) {
        last = now;
        now = next;
        active = false;
        if (!now.id) return !last.id;
        if (last.id != now.id || last.cx != now.cx || last.cy != now.cy || last.fx != now.fx ||
            last.fy != now.fy || last.w != now.w || last.slope != now.slope || last.offset != now.offset)
            return false;
        if (std::equal(now.view, now.view + 16, last.view)) return true;
        // Row vectors: current view -> world -> previous view. Combine
        // before applying it to the vertices to avoid world-space rounding.
        for (int j = 0; j < 3; ++j) {
            double shift = last.view[12 + j];
            for (int i = 0; i < 3; ++i) {
                double dot = 0;
                for (int k = 0; k < 3; ++k)
                    dot += double(now.view[4 * k + i]) * last.view[4 * k + j];
                if (i == j && !(dot > .97 && dot < 1.001)) return false;
                m[i][j] = float(dot);
                shift -= double(now.view[12 + i]) * dot;
            }
            m[3][j] = float(shift);
        }
        active = true;
        return true;
    }
    bool project(const Vertex &v, Vertex &p) const {
        // GS depth is affine in reciprocal clip W. Reject UI and passes
        // whose texture coordinates do not use this camera's projection.
        if (!active || !(v.q > 0 && std::abs(now.slope * v.q + now.offset - float(v.z)) < 8.f)) return false;
        float x = (float(v.x) + .5f - now.cx) / now.fx, y = (float(v.y) + .5f - now.cy) / now.fy;
        auto axis = [&](int j) { return x * m[0][j] + y * m[1][j] + m[2][j] / now.w + v.q * m[3][j]; };
        float ratio = axis(2) * last.w;
        if (!(ratio > .75f && ratio < 1.25f)) return false;
        float px = last.cx + last.fx * axis(0) / ratio, py = last.cy + last.fy * axis(1) / ratio;
        float q = v.q / ratio, z = last.slope * q + last.offset;
        if (!(px >= 0 && px < 65536 && py >= 0 && py < 65536 && z >= 0 && z < 16777216 && std::abs(px - v.x) < 1536 &&
              std::abs(py - v.y) < 1536))
            return false;
        p = v;
        p.x = U(px);
        p.y = U(py);
        p.z = U(z + .5f);
        p.q = q;
        return true;
    }
};
inline Camera pending;
inline Orbit orbit;

struct Shape {
    U key, next;
    Vertex p[3];
};
struct Pose {
    std::array<U, 16384> heads{};
    std::vector<Shape> shapes;
    void clear() {
        heads.fill(0);
        shapes.clear();
    }
    void add(U key, const Vertex *p, int n) {
        auto &head = heads[key % heads.size()];
        shapes.push_back({key, head, {p[0], p[1], p[n - 1]}});
        head = static_cast<U>(shapes.size());
    }
    const Vertex *search(U key, const Vertex *p, int n, int &cost, bool &truncated) const {
        const Vertex *best = nullptr;
        // UVs are shared by copies of the same enemy. Never pair a newly
        // visible limb with one on the adjacent actor. Allow faster pans
        // on large surfaces, but reject discontinuities across a face.
        const int span = std::max(std::abs(int(p[1].x) - int(p[0].x)), std::abs(int(p[1].y) - int(p[0].y)));
        const int limit = n == 2 ? 160 : std::min(512, 256 + span / 4);
        const int bound = n * limit * limit;
        int budget = 64;
        U i = heads[key % heads.size()];
        for (; i && budget--; i = shapes[i - 1].next) {
            const auto &s = shapes[i - 1];
            if (s.key != key) continue;
            int d = 0, dx = 0, dy = 0;
            for (int j = 0; j < n; ++j) {
                const int x = int(p[j].x) - int(s.p[j].x), y = int(p[j].y) - int(s.p[j].y);
                const auto z = p[j].z, w = s.p[j].z;
                if (j == 0) {
                    dx = x;
                    dy = y;
                }
                if (x < -limit || x > limit || y < -limit || y > limit ||
                    std::abs(x - dx) + std::abs(y - dy) > 96 + span / 3 ||
                    std::max(z, w) - std::min(z, w) > std::max(z, w) / 6) {
                    d = cost;
                    break;
                }
                // Mirrored limbs can share UVs and even overlap in the image.
                const int depth =
                    n == 3 ? int(4096.f * float(std::max(z, w) - std::min(z, w)) / float(std::max(1u, std::max(z, w)))) : 0;
                d += x * x + y * y + depth * depth;
            }
            if (d < cost && d < bound) {
                if (!d) {
                    cost = 0;
                    return s.p;
                }
                best = s.p;
                cost = d;
            }
        }
        truncated = i != 0;
        return best;
    }
    const Vertex *match(U key, const Vertex *p, int n, const Vertex *projected) const {
        // Score the complete face both ways. A moving actor can remain
        // centred on screen as the scenery scrolls past.
        int cost = 3 * 512 * 512;
        bool truncated = false;
        const Vertex *best = projected ? search(key, projected, n, cost, truncated) : nullptr;
        // A forest can have hundreds of identical UVs. With only a partial
        // candidate list, trust a match within one pixel of the reprojected
        // face, otherwise use the camera instead of borrowing another tree.
        if (truncated) return cost <= n * 16 * 16 ? best : nullptr;
        if (cost) {
            if (const auto *local = search(key, p, n, cost, truncated)) return local;
        }
        return best;
    }
};
// Integer phase in units of 1/rate of a 30 Hz pose. Each slot is sampled
// once, including at non-integral multiples such as 144 and 165 Hz.
inline constexpr U maxLayers = 16;
inline U layers = 2;
// If a batch ends between game updates, even its last pose needs
// private storage. The current guest image always occupies layer zero.
constexpr U storage(U rate) {
    return rate ? std::max(2u, rate / 30 + (rate % 30 ? 2u : 0u)) : maxLayers;
}
inline U requestedRate() {
    const auto choice = journey::motion.load(std::memory_order_relaxed);
    if (choice < 0 || choice >= journey::rateCount) return 60;
    const U rate = journey::frameRates[choice];
    // Gamescope can block acquire even under Mailbox. Never queue poses
    // beyond its refresh rate at the expense of the game and sound clocks.
    const U hz = journey::gamescopeHz.load(std::memory_order_relaxed);
    if (!hz || (rate && rate <= hz)) return rate;
    // A partial batch below 60 Hz leaves some fields without a slot.
    // Use the original cadence there to avoid a backwards pose.
    return hz < 60 ? 30 : hz;
}
inline U frameLatency(U overrideValue) {
    // A full 90 Hz batch needs three images plus room for the compositor.
    if (overrideValue || !journey::gamescopeHz.load(std::memory_order_relaxed)) return overrideValue;
    return requestedRate() > 60 ? 4 : 0;
}
struct Cadence {
    U rate = 0, phase = 0;
    struct Batch {
        U count = 2, split = 1, first = 30, rate = 60;
        float time(U i) const { return float(first + i * 30) / rate; }
        U layer(U i) const { return first + i * 30 == rate ? 0 : i + 1; }
    };
    Batch next(U hz) {
        if (rate != hz) {
            phase = 0;
            rate = hz;
        }
        const U first = 30 - phase;
        phase += rate;
        const U count = phase / 30;
        phase %= 30;
        return {count, (rate + 60 - 2 * first) / 60, first, rate};
    }
};
inline Cadence cadence;
struct Page {
    U generation = 0, projected = 0, shown = 0, moved = 0, triangles = 0, sprites = 0, matched = 0;
    Cadence::Batch batch{};
    bool second = false;
};
// Adjacent triangles may use different materials at the same corner.
// Use a single projected position for the whole strip, including newly
// exposed faces that lack a corresponding triangle in the previous pose.
struct Corner {
    U x, y, z, generation, mx, my, mz;
};
inline std::array<std::array<Corner, 32768>, maxLayers - 1> corners{};

// Neighbouring faces in a strip usually belong to the same moving part.
// Track its drift relative to the camera, not the absolute screen velocity.
struct Neighbour {
    U generation, material;
    Vertex here, there;
    bool nearby(const Vertex &v, U tex, U pose) const {
        return generation == pose && material == tex && std::abs(int(v.x) - int(here.x)) < 384 &&
               std::abs(int(v.y) - int(here.y)) < 384 && std::max(v.z, here.z) - std::min(v.z, here.z) < v.z / 24;
    }
};
inline Neighbour neighbour{};
inline Pose poses[2];
inline Page pages[2];
inline U page = ~0u, serial = 0;
inline U presented = ~0u;
inline bool selected = false;
inline bool secondary(U bp) {
    return journey::motion != 0 && bp == presented;
}
inline void reset() {
    selected = false;
    page = ~0u;
    serial = 0;
    pending = {};
    orbit = {};
    for (auto &table : corners) table.fill({});
    cadence = {};
    neighbour = {};
    presented = ~0u;
    for (auto &p : pages)
        p = {};
    for (auto &p : poses)
        p.clear();
}

inline U mix(U key, U x) {
    return (key ^ x) * 16777619u;
}
// Field meshes store UVs on a 1/4096 lattice. Quantize on that grid
// after undoing perspective. Coarser bins split half-step coordinates
// according to rounding error on alternate frames.
inline U uv(float a, int n = 3) {
    return static_cast<U>(
        static_cast<int>((std::isfinite(a) ? std::clamp(a, -4096.f, 4096.f) : 0.f) * (n == 3 ? 4096.f : 512.f) + 0.5f));
}
inline U identity(const Vertex *p, int n, const U *setup, U tag, bool fst) {
    U key = mix(mix(tag, setup[0]), setup[15]);
    if (n == 3 && (tag >> 16)) {
        // A replacement mesh uses the host material table. The GS texture
        // bit is off, and hundreds of faces may share the same UVs. Pair
        // the indexed triangle, not an arbitrary face near its centre.
        for (int i = 0; i < 3; ++i) key = mix(key, p[i].u);
    } else if (setup[0] & 2u) {
        for (int i = 0; i < n; ++i) {
            const auto &v = p[i];
            const float w = v.q != 0 ? 1.f / v.q : 0;
            key = mix(mix(key, fst ? v.u : uv(v.s * w, n)), fst ? v.v : uv(v.t * w, n));
        }
    }
    if (n == 2) {
        // Keep sprite layers and their drop shadows separate.
        key = mix(mix(key, p[1].z), setup[12]);
        key = mix(mix(key, p[1].x - p[0].x), p[1].y - p[0].y);
        key = mix(key, p[1].r);
    }
    return key ^ (key >> 16);
}
inline void between(Vertex &v, const Vertex &old, bool perspective, float t = .5f) {
    // t is the weight of the earlier pose before perspective division.
    if (perspective && v.q > 0 && old.q > 0 && std::isfinite(v.q + old.q)) {
        const float divisor = t * v.q + (1 - t) * old.q;
        t = t * v.q / divisor;
        const float scale = old.q / divisor;
        v.s *= scale;
        v.t *= scale;
        v.q *= scale;
    }
    const auto lerp = [t](U now, U prev) { return U(float(now) + (float(prev) - float(now)) * t + .5f); };
    v.x = lerp(v.x, old.x);
    v.y = lerp(v.y, old.y);
    if (v.z != old.z) v.z = U(double(v.z) + (double(old.z) - v.z) * t);
}

template<class Emit>
inline bool samples(Emit emit, U *out, const U *rec, const U *setup, const Vertex *v, int ofx, int ofy, float scale, bool fst,
                   bool iip) {
    const U bp = setup[1], kind = rec[1] & 255u;
    if ((bp != 0 && bp != 4096) || setup[2] != 8 || setup[3] != 0 || (rec[3] & 65535u) >= 512) return false;
    if (kind == 1 && !(setup[0] & 2u) && rec[2] == 0 && rec[3] == (511u | (447u << 16)) && v[1].z == 1) {
        if (page == bp) reset();
        page = bp;
        if (!orbit.advance(pending)) {
            poses[serial & 1].clear();
            neighbour = {};
        }
        auto &p = pages[bp >> 12];
        p = {++serial};
        const auto hz = requestedRate();
        p.batch = cadence.next(hz && storage(hz) <= layers ? hz : layers * 30);
        poses[serial & 1].clear();
    }
    if (page != bp) return false;
    auto &stats = pages[bp >> 12];
    const Vertex *old = nullptr, *previous = nullptr;
    Vertex projected[3];
    if (kind <= 1) {
        const int n = kind ? 2 : 3;
        U key = identity(v, n, setup, rec[1], fst);
        // Dialogue uploads one letter at a time into the same 32x32 tile.
        // Matching UVs alone pulls a newly revealed letter towards its
        // neighbour and can even move the first line when the search fills.
        // Keep the source column and, when available, the resolved glyph.
        // Leave Y free so a whole line can still scroll between pages.
        if (kind && (setup[0] & 2u) && setup[12] == 0x3f6c && setup[14] == 20 && setup[15] == 0x505)
            key = mix(mix(key, v[0].x), rec[25]);
        // In a pan the previous position of a fixed point may be far
        // outside the local animation search radius.
        const bool fixed = !kind && !fst && orbit.active && orbit.project(v[0], projected[0]) &&
                           orbit.project(v[1], projected[1]) && orbit.project(v[2], projected[2]);
        const auto &last = poses[1 - (serial & 1)];
        old = last.match(key, v, n, fixed ? projected : nullptr);
        poses[serial & 1].add(key, v, n);
        if (kind)
            ++stats.sprites;
        else
            ++stats.triangles;
        if (fixed) ++stats.projected;
        if (fixed && old) {
            neighbour = {serial, setup[15], projected[2], old[2]};
        } else if (fixed && neighbour.nearby(projected[0], setup[15], serial)) {
            // A newly visible triangle has no UV match. Keep it with the
            // surrounding limb rather than moving it with the scenery.
            int dx = int(neighbour.there.x) - int(neighbour.here.x);
            int dy = int(neighbour.there.y) - int(neighbour.here.y);
            if (std::abs(dx) + std::abs(dy) > 4) {
                for (auto &a : projected) {
                    a.x = std::clamp(int(a.x) + dx, 0, 65535);
                    a.y = std::clamp(int(a.y) + dy, 0, 65535);
                }
            }
        }
        previous = old ? old : (fixed ? projected : nullptr);
        if (previous) ++stats.matched;
    }
    const auto interpolate = [&](U layer, float weight) {
        std::memcpy(out, rec, 28 * sizeof(U));
        // A name above the dialogue scissor is already in its final position.
        // Its source glyphs scroll with the text, but the tab stays put.
        const bool pinned = kind && (rec[1] >> 16) >= 32768u && rec[26] == 1 &&
                            (rec[2] >> 16) < (setup[11] & 65535u);
        if (!kind) {
            Vertex p[] = {v[0], v[1], v[2]};
            bool changed = false;
            for (int i = 0; i < 3; ++i) {
                U hash = mix(mix(v[i].x, v[i].y), v[i].z);
                auto &table = corners[layer - 1];
                auto &c = table[(hash ^ (hash >> 16)) % table.size()];
                if (previous) between(p[i], previous[i], !fst && ((setup[0] & 2u) || (rec[1] >> 16)), weight);
                if (c.generation == serial && c.x == v[i].x && c.y == v[i].y && c.z == v[i].z) {
                    p[i].x = c.mx;
                    p[i].y = c.my;
                    p[i].z = c.mz;
                } else {
                    c = {v[i].x, v[i].y, v[i].z, serial, p[i].x, p[i].y, p[i].z};
                }
                changed |= p[i].x != v[i].x || p[i].y != v[i].y;
            }
            if (changed) {
                int box[4];
                if (!prim_setup::triangle(out, box, p, ofx, ofy, scale, setup[10], setup[11], fst, iip)) return false;
                if (box[0] > box[2] || box[1] > box[3] || box[2] >= 512) return false;
                out[1] = rec[1];
                out[2] = U(box[0]) | (U(box[1]) << 16);
                out[3] = U(box[2]) | (U(box[3]) << 16);
                ++stats.moved;
            }
        } else if (old && !pinned && (v->x != old->x || v->y != old->y)) {
            // Keep the typeset glyph width and UVs. Translate the whole sprite.
            for (int j = 0; j < 2; ++j) {
                const int dx = j ? int(old->y) - int(v->y) : int(old->x) - int(v->x);
                const float x = std::bit_cast<float>(rec[4 + j]) + float(dx) * weight / 16;
                const float end = x + std::bit_cast<float>(rec[6 + j]);
                const int lo = std::max(int(setup[10 + j] & 65535u), int(std::ceil(std::min(x, end))));
                const int hi = std::min(int(setup[10 + j] >> 16), int(std::ceil(std::max(x, end))) - 1);
                if (hi < lo) return false;
                const int shift = j * 16;
                const U mask = ~(65535u << shift);
                out[4 + j] = std::bit_cast<U>(x);
                out[2] = (out[2] & mask) | (U(lo) << shift);
                out[3] = (out[3] & mask) | (U(hi) << shift);
            }
            ++stats.moved;
        }
        // Reserve 0..2047 for guest primitives. Each other 512-pixel
        // strip has independent colour and depth, sharing texture inputs.
        const U offset = 2048 + 512 * (layer - 1);
        out[1] |= 512u;
        out[2] += offset;
        out[3] += offset;
        return true;
    };
    bool emitted = false;
    for (U i = 0; i < stats.batch.count; ++i) {
        U layer = stats.batch.layer(i);
        if (layer && layer < layers && interpolate(layer, 1.f - stats.batch.time(i))) {
            emit(out);
            emitted = true;
        }
    }
    return emitted;
}
inline bool sample(U *out, const U *rec, const U *setup, const Vertex *v, int ofx, int ofy, float scale,
                   bool fst, bool iip) {
    return samples([](const U *) {}, out, rec, setup, v, ofx, ofy, scale, fst, iip);
}

// Advance only at vblank. Redraws, sparse captures, CRT and menu repaints
// must agree about which pose belongs to this refresh.
inline U displayLayer = 0;
inline U beginSlot = 0, endSlot = 0;
inline void select(U bp) {
    displayLayer = beginSlot = endSlot = 0;
    selected = true;
    presented = ~0u;
    if (bp != 0 && bp != 4096) {
        selected = false;
        return;
    }
    Page &p = pages[bp >> 12];
    if (journey::motion == 0 || !p.moved || p.matched * 3 < p.triangles + p.sprites) return;
    if (p.generation != p.shown) {
        endSlot = p.batch.split;
    } else if (p.second) {
        beginSlot = p.batch.split;
        endSlot = p.batch.count;
    }
    if (beginSlot < endSlot) {
        displayLayer = p.batch.layer(endSlot - 1);
        if (displayLayer) presented = bp;
    }
}
// The display callback precedes the GS vblank notification. Account for a
// held page here even if the caller captured only selected refreshes.
inline void finish(U bp, U tick) {
    if (bp != 0 && bp != 4096) {
        selected = false;
        return;
    }
    Page &p = pages[bp >> 12];
    p.second = p.shown != p.generation;
    p.shown = p.generation;
    if (trace() && selected)
        std::fprintf(stderr,
                     "[motion] %u page %x pose %u sample %d triangles %u sprites %u matched %u moved %u camera %u\n", tick,
                     bp, p.generation, int(secondary(bp)), p.triangles, p.sprites, p.matched, p.moved, p.projected);
    selected = false;
}
} // namespace ps2::gs::gpu::motion
