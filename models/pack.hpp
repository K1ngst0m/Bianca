#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace ps2::gs::model {

struct Vec {
    float x, y, z;
    Vec operator+(Vec v) const { return {x + v.x, y + v.y, z + v.z}; }
    Vec operator-(Vec v) const { return {x - v.x, y - v.y, z - v.z}; }
    Vec operator*(float f) const { return {x * f, y * f, z * f}; }
    float dot(Vec v) const { return x * v.x + y * v.y + z * v.z; }
    bool bounded() const { return std::abs(x) <= 2 && std::abs(y) <= 2 && std::abs(z) <= 2; }
};

using Word = std::uint32_t;
struct Point {
    Vec position, normal;
    float u, v, joint[4], weight[4];
};
struct Face {
    Word a, b, c, material;
};
static_assert(sizeof(Point) == 64 && sizeof(Face) == 16 && sizeof(Vec) == 12);
static_assert(std::endian::native == std::endian::little);
constexpr Word adultNormal = 1, deboraYoung = 2, deboraAdult = 3;
struct Mesh {
    Word target = 0;
    std::array<Vec, 21> pivot;
    std::vector<Point> points;
    std::vector<Word> colors;
    std::vector<Face> faces;
};
inline Mesh mesh, daughter[2];

// BIAMOD01 has no pointers, paths, compressed payloads or executable code.
// Commit the atlas and the rig together only after validating the entire file.
inline void load(const std::filesystem::path &path, std::vector<Word> &tables,
                 Mesh &output = mesh, Word expected = adultNormal) {
    namespace fs = std::filesystem;
    output = {};
    const auto start = tables.size();
    try {
        auto check = [](bool ok, const char *what) {
            if (!ok) throw std::runtime_error(what);
        };
        check(fs::is_regular_file(fs::symlink_status(path)) &&
                  fs::is_directory(fs::symlink_status(path.parent_path())) &&
                  fs::is_directory(fs::symlink_status(path.parent_path().parent_path())),
              "missing file or linked model path");
        check(fs::file_size(path) <= 40 * 1024 * 1024, "file over 40 MiB");
        std::ifstream in(path, std::ios::binary);
        auto read = [&](auto *dest, size_t count) {
            check(bool(in.read(reinterpret_cast<char *>(dest), sizeof(*dest) * count)), "truncated file");
        };
        char magic[8];
        read(magic, 8);
        const bool painted = expected == deboraYoung || expected == deboraAdult;
        check(std::string_view(magic, 8) == (painted ? "BIAMOD02" : "BIAMOD01"), "unsupported file version");
        Word header[5];
        read(header, 5);
        const auto [target, materials, points, faces, joints] = header;
        check(target == expected && joints == 21 && (!painted || materials == 1), "unsupported target or skeleton");
        check(materials >= 1 && materials <= 4 && points >= 3 && points <= 65535 && faces >= 1 && faces <= 65535,
              "bad mesh counts");

        Mesh next;
        next.target = target;
        read(next.pivot.data(), joints);
        for (auto p : next.pivot)
            check(p.bounded(), "invalid joint center");
        next.points.resize(points);
        read(next.points.data(), points);
        for (const auto &p : next.points) {
            float n = p.normal.dot(p.normal);
            check(p.position.bounded() && n >= 0.809999f && n <= 1.210001f && std::abs(p.u) <= 16 &&
                      std::abs(p.v) <= 16,
                  "bad vertex");
            float sum = 0;
            for (unsigned j = 0; j < 4; ++j) {
                float k = p.joint[j], w = p.weight[j];
                check(k >= 0 && k < joints && k == std::floor(k) && w >= 0 && w <= 1, "bad skinning data");
                sum += w;
            }
            check(std::abs(sum - 1) <= 0.001001f, "bad weight sum");
        }
        if (painted) {
            next.colors.resize(points);
            read(next.colors.data(), points);
        }
        next.faces.resize(faces);
        read(next.faces.data(), faces);
        for (auto f : next.faces)
            check(f.a < points && f.b < points && f.c < points && f.a != f.b && f.a != f.c && f.b != f.c &&
                      f.material < materials,
                  "bad face");

        std::array<Word, 12> directory{};
        Word remaining = painted ? 1048576 : 8388608;
        for (Word i = 0; i < materials; ++i) {
            Word dims[2];
            read(dims, 2);
            for (Word d : dims)
                check(std::has_single_bit(d) && d <= 2048, "bad texture dimensions");
            Word n = dims[0] * dims[1];
            check(n <= remaining, "texture budget exceeded");
            remaining -= n;
            auto offset = tables.size();
            directory[3 * i] = Word(offset);
            directory[3 * i + 1] = dims[0];
            directory[3 * i + 2] = dims[1];
            tables.resize(offset + n);
            read(tables.data() + offset, n);
        }
        check(in.peek() == EOF && !in.bad(), "unexpected trailing data");
        tables.insert(tables.end(), directory.begin(), directory.end());
        output = std::move(next);
        std::fprintf(stderr, "[model] loaded v%d target %u, %u vertices, %u triangles\n", painted ? 2 : 1,
                     target, points, faces);
    } catch (const std::exception &e) {
        tables.resize(start);
        std::fprintf(stderr, "[model] %s, keeping original\n", e.what());
    }
}

} // namespace ps2::gs::model
