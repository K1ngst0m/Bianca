#include "geometry.hpp"
#include "guest_actor.hpp"
#include "memory.hpp"

namespace bianca {
namespace {
bool valid(uint32_t p, uint32_t size) {
    return p >= 0x100000 && p <= 0x2000000 && size <= 0x2000000 - p;
}
bool finite(const Vector &v) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}
} // namespace

bool readCollision(const View &v, detail::Memory m, Collision &out) {
    static_assert(sizeof(Vector) == 16 && sizeof(Face) == 16 && sizeof(Transform) == 64);
    const uint32_t root = m.word(0x8a7f50), props = m.word(0x843b10);
    if (!valid(root, 32) || m.string(root + 4, 3) != "[w_" || m.string(root + 7, v.map.size()) != v.map ||
        m.bytes[root + 7 + v.map.size()] != ' ' || props > 256)
        return false;
    const uint32_t groups = m.word(root);
    if (!groups || groups > 256 || !valid(root + 32, groups * 4))
        return false;
    v.map.copy(out.map.data(), out.map.size());
    size_t budget = 512 * 1024 - 32;
    auto group = [&](uint32_t p, uint32_t prop) {
        const bool local = prop && p == detail::GuestActor::shelfShape && detail::GuestActor::expanded(m);
        if ((!valid(p, 96) && !local) || m.string(p, 4) != "*AT*")
            return false;
        const uint32_t n = m.word(p + 24), type = m.word(p + 28);
        const uint32_t points = m.word(p + 80), faces = m.word(p + 84);
        if (!n || n > 4096 || type > 2 || (type == 0) != (prop != 0) || points >= faces ||
            (faces - points) % 16 || faces - points > 0x40000)
            return false;
        if (local ? (points != p + 96 || faces != p + 224 || n != 4)
                  : (!valid(points, faces - points) || !valid(faces, n * 16)))
            return false;
        const uint32_t bytes = 32 + (prop ? 64 : 0) + (faces - points) + n * 16;
        if (bytes > budget)
            return false;
        budget -= bytes;
        Group shape{
            Surface(type),         m.read<std::array<char, 16>>(p + 8), 0, uint32_t(out.points.size()),
            (faces - points) / 16, uint32_t(out.faces.size()),          n, {}};
        if (prop) {
            shape.flags = m.word(prop + 96);
            shape.transform = m.read<Transform>(prop);
            const auto &t = shape.transform;
            if (!finite(t.position) || !finite(t.previous) || !finite(t.rotation) || !finite(t.scale))
                return false;
        }
        for (unsigned j = 0; j < shape.points; ++j) {
            const auto point = m.read<Vector>(points + j * 16);
            if (!finite(point))
                return false;
            out.points.push_back(point);
        }
        for (unsigned j = 0; j < n; ++j) {
            const auto face = m.read<Face>(faces + j * 16);
            for (unsigned i = 0; i < 4; ++i)
                if (face.indices[i] >= shape.points && !(i == 3 && face.indices[i] == 0xffff))
                    return false;
            out.faces.push_back(face);
        }
        out.groups.push_back(shape);
        return true;
    };
    for (unsigned i = 0; i < groups; ++i)
        if (!group(m.word(root + 32 + i * 4), 0))
            return false;
    for (unsigned i = 0; i < props; ++i) {
        const uint32_t prop = 0x843b30 + 112 * i, desc = m.word(prop + 68);
        if ((m.word(prop + 96) & 0x101) != 0x101)
            continue;
        const auto offset = desc - (detail::GuestActor::tower + 288);
        const bool local =
            (offset == 2 * 64 || offset == 4 * 64 || offset == 5 * 64) && detail::GuestActor::expanded(m);
        if (!valid(desc, 64) && !local)
            return false;
        if (const auto shape = m.word(desc + 52); shape && !group(shape, prop))
            return false;
    }
    return true;
}
} // namespace bianca
