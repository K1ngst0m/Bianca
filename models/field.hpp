#pragma once

#include "adult.hpp"
#include "guest.hpp"
#include "../gpu/gpu.hpp"
#include <cstddef>
#include <cstring>
#include <functional>

namespace ps2::gs::model {

extern "C" bool dq5_field_projection(float *camera);

// The game switches texture pages in the middle of this actor. Retain
// both draw runs and the intervening transfers until the whole packet
// matches. Any interruption replays the original commands in order.
class Capture {
    Resident guest;
    State runs[2]{};
    std::array<Vertex, adult::total> vertices{};
    std::array<Vec, adult::total> view{};
    std::vector<Vertex> projected;
    struct Transfer {
        size_t at;
        std::function<void()> run;
    };
    std::vector<Transfer> transfers;
    size_t count = 0, bytes = 0;
    std::uint64_t hash = 0;

    bool replace() {
        float c[80];
        Camera camera;
        if (hash != adult::signature || !bytes || !dq5_field_projection(c)) return false;
        if (!camera.restore(c, vertices, view) || !skin(adult::recover(view, camera), camera, projected)) {
            static bool warned = false;
            if (!warned) std::fprintf(stderr, "[model] incomplete pose or invalid projection, keeping original\n");
            warned = true;
            return false;
        }

        State state = runs[0];
        state.prim = 3 | 8 | 512; // Gouraud triangles in the actor's depth context
        state.prmodecont = 1;
        ++g_setup_generation;
        for (auto f : mesh.faces) {
            Vertex triangle[] = {projected[f.a], projected[f.b], projected[f.c]};
            gpu::draw(state, triangle, 3, f.material + 1);
        }
        static bool announced = false;
        if (!announced) {
            std::fprintf(stderr, "[model] replaced adult field outfit\n");
            announced = true;
        }
        return true;
    }

    void replay(size_t first, size_t last) {
        ++g_setup_generation;
        for (size_t i = first; i < last; i += 3)
            gpu::draw(runs[i >= adult::split], vertices.data() + i, 3);
    }

    void finish(bool replaced) {
        size_t pos = 0;
        for (auto &command : transfers) {
            if (!replaced) replay(pos, command.at);
            command.run();
            pos = command.at;
        }
        if (!replaced) replay(pos, count);
        ++g_setup_generation;
        transfers.clear();
        bytes = count = 0;
    }

    bool accept(const State &s, int path) {
        if (path != 1 || (s.prim & 7) != 4) return false;
        auto attr = (s.prmodecont & 1) ? s.prim : s.prmode;
        auto tex = s.ctx[1].tex0;
        if ((attr & 0x3f8) != 0x238 || ((tex >> 20) & 0x3fff) != 0x1dd3) return false;
        unsigned run = count >= adult::split;
        if (count && count != adult::split) {
            const State &base = runs[run];
            if (std::memcmp(&s.ctx[1], &base.ctx[1], sizeof(Context)) || s.prim != base.prim ||
                s.prmode != base.prmode || s.prmodecont != base.prmodecont ||
                std::memcmp(&s.texclut, &base.texclut, offsetof(State, bitbltbuf) - offsetof(State, texclut)))
                return false;
        }

        // Quantize before hashing to tolerate perspective divide rounding.
        // The prefix only opens a transaction. It never suppresses a draw.
        auto next = count ? hash : 14695981039346656037ULL;
        for (auto &v : s.queue) {
            if (!(v.q > 0 && std::isfinite(v.q))) return false;
            for (float u : {v.s / v.q, v.t / v.q}) {
                if (!(u >= 0 && u <= 1)) return false;
                next = (next ^ Word(u * 16 + .28809f)) * 1099511628211ULL;
            }
        }
        if (!adult::matches(count + 3, next)) return false;
        if (!count || count == adult::split) runs[run] = s;
        hash = next;
        for (auto &v : s.queue)
            vertices[count++] = v;
        if (count == adult::total) finish(replace());
        return true;
    }

  public:
    void flush() {
        if (count) finish(false);
    }

    void draw(const State &s, int n, int path) {
        if (guest.age >= 0) {
            flush();
            if (guest.draw(s, path)) return;
        }
        if (mesh.target == adultNormal) {
            if (accept(s, path)) return;
            if (count) {
                flush();
                if (accept(s, path)) return;
            }
        }
        gpu::draw(s, s.queue, n);
    }

    template <class F> void transfer(F command) {
        if (count && transfers.size() < 256) {
            transfers.push_back({count, std::move(command)});
        } else {
            flush();
            command();
        }
    }

    void begin(const State &s) {
        if (!count)
            gpu::image_begin(s);
        else
            transfer([s] { gpu::image_begin(s); });
    }

    void data(const std::uint8_t *p, size_t n) {
        guest.texture(p, n);
        if (count && n <= 65536 - bytes) {
            bytes += n;
            transfer([copy = std::vector<std::uint8_t>(p, p + n)] { gpu::image_data(copy.data(), copy.size()); });
        } else {
            flush();
            gpu::image_data(p, n);
        }
    }
};

inline Capture capture;

} // namespace ps2::gs::model
