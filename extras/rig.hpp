#pragma once
#include "container.hpp"
#include <cgltf.h>
#define STBI_NO_STDIO
#include <stb_image.h>
#include <array>
#include <bit>
#include <cmath>
#include <memory>

namespace extras {
struct Model {
    const char *name, *output, *sha;
    unsigned slot;
    size_t length;
    bool valid(View bytes) const { return bytes.size() == length && digest(bytes) == sha; }
};
inline constexpr Model models[] = {
    {"Debora-Young.glb", "debora-young.bmodel", "172f27dac92916180a702673460d6a18d2bcb5c817c4bb1739c881def6bd53c1", 2, 147036},
    {"Debora-Adult.glb", "debora-adult.bmodel", "e6f0450c986d0f58906c68b2d7c7fa7fef17c60cb82e7fe6d7fa286d98e3c13a", 3, 236736}
};

namespace rig {
inline constexpr std::string_view joints[] = {
    "root", "hips", "spine", "chest", "neck", "head",
    "upperarm_L", "forearm_L", "hand_L", "upperarm_R", "forearm_R", "hand_R",
    "thigh_L", "shin_L", "foot_L", "thigh_R", "shin_R", "foot_R",
    "braid", "braidTip", "skirt"
};
inline void scalar(Output &out, double x) {
    require(std::isfinite(x), "Invalid rig component.");
    out.u32(std::bit_cast<uint32_t>(float(x)));
}
inline auto read(const cgltf_accessor *a, size_t index, int n) {
    std::array<float, 16> value{};
    require(a && index < a->count && cgltf_accessor_read_float(a, index, value.data(), n),
            "Cannot read embedded rig attribute.");
    return value;
}
inline void pivot(Output &out, std::array<float, 16> bind, double height) {
    // Solve the inverse-bind transform for the pivot in model space.
    double a[3][4];
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 4; ++k)
            a[i][k] = bind[4 * k + i];
    for (int col = 0; col < 3; ++col) {
        int best = col;
        for (int j = col + 1; j < 3; ++j)
            if (std::abs(a[j][col]) > std::abs(a[best][col]))
                best = j;
        if (best != col)
            std::swap(a[col], a[best]);
        double q = a[col][col];
        require(std::abs(q) > 1e-7, "Invalid inverse bind.");
        for (double &x : a[col])
            x /= q;
        for (int j = 0; j < 3; ++j) {
            if (j == col)
                continue;
            double k = a[j][col];
            for (int v = 0; v < 4; ++v)
                a[j][v] -= k * a[col][v];
        }
    }
    for (auto &row : a)
        scalar(out, -row[3] / height);
}

inline Bytes convert(const Model &asset, View bytes) {
    require(asset.valid(bytes), "Wrong model version. Choose the matching Bianca-Assets folder.");
    cgltf_options options{};
    cgltf_data *raw{};
    require(cgltf_parse(&options, bytes.data(), bytes.size(), &raw) == cgltf_result_success,
            "Invalid companion GLB.");
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> owner(raw, cgltf_free);
    auto &doc = *raw;
    require(doc.file_type == cgltf_file_type_glb && doc.buffers_count == 1 && !doc.buffers[0].uri &&
            doc.images_count == 1 && !doc.images[0].uri && doc.images[0].buffer_view &&
            cgltf_load_buffers(&options, &doc, nullptr) == cgltf_result_success &&
            cgltf_validate(&doc) == cgltf_result_success && doc.skins_count == 1 && doc.meshes_count == 1 &&
            doc.meshes[0].primitives_count == 1, "Expected a self-contained skin.");
    auto &skin = doc.skins[0];
    auto &mesh = doc.meshes[0].primitives[0];
    auto *position = cgltf_find_accessor(&mesh, cgltf_attribute_type_position, 0);
    auto *normal = cgltf_find_accessor(&mesh, cgltf_attribute_type_normal, 0);
    auto *uv = cgltf_find_accessor(&mesh, cgltf_attribute_type_texcoord, 0);
    auto *color = cgltf_find_accessor(&mesh, cgltf_attribute_type_color, 0);
    auto *bone = cgltf_find_accessor(&mesh, cgltf_attribute_type_joints, 0);
    auto *weight = cgltf_find_accessor(&mesh, cgltf_attribute_type_weights, 0);
    auto *indices = mesh.indices;
    require(skin.joints_count == std::size(joints) && position && position->count <= 65535 &&
            indices && indices->count <= 3 * 65535 && !(indices->count % 3), "Unexpected rig type.");
    double height = 0;
    for (size_t i = 0; i < position->count; ++i)
        height = std::max(height, double(read(position, i, 3)[1]));
    require(height > 0.01, "Invalid field height.");
    Output out;
    out.fixed("BIAMOD02", 8);
    out.u32(asset.slot);
    out.u32(1);
    out.u32(uint32_t(position->count));
    out.u32(uint32_t(indices->count / 3));
    out.u32(uint32_t(skin.joints_count));
    std::array<unsigned, std::size(joints)> remap{};
    for (unsigned i = 0; i < std::size(joints); ++i) {
        size_t j = 0;
        while (j < skin.joints_count && (!skin.joints[j]->name || joints[i] != skin.joints[j]->name))
            ++j;
        require(j < skin.joints_count, "Missing field joint.");
        remap[j] = i;
        pivot(out, read(skin.inverse_bind_matrices, j, 16), height);
    }
    Bytes light;
    for (size_t i = 0; i < position->count; ++i) {
        auto vector = [&](const cgltf_accessor *stream, int count, double divisor = 1) {
            auto v = read(stream, i, count);
            for (int j = 0; j < count; ++j)
                scalar(out, v[j] / divisor);
        };
        vector(position, 3, height);
        vector(normal, 3);
        vector(uv, 2);
        auto names = read(bone, i, 4);
        for (int j = 0; j < 4; ++j)
            scalar(out, remap.at(unsigned(names[j])));
        vector(weight, 4);
        auto c = read(color, i, 4);
        for (int k = 0; k < 4; ++k)
            light.push_back(uint8_t(std::lround(255.0 * c[k])));
    }
    out.raw(light);
    for (size_t i = 0; i < indices->count; ++i) {
        out.u32(uint32_t(cgltf_accessor_read_index(indices, i)));
        if (i % 3 == 2)
            out.u32(0);
    }
    auto *image = doc.images[0].buffer_view;
    auto *encoded = cgltf_buffer_view_data(image);
    int w{}, h{}, channels{};
    require(encoded && stbi_info_from_memory(encoded, int(image->size), &w, &h, &channels) &&
            w > 0 && w <= 1024 && h > 0 && h <= 1024, "Invalid field texture.");
    std::unique_ptr<uint8_t, decltype(&stbi_image_free)> rgba(
        stbi_load_from_memory(encoded, int(image->size), &w, &h, &channels, 4), stbi_image_free);
    require(bool(rgba), "Cannot decode field texture.");
    out.u32(w);
    out.u32(h);
    out.raw(View(rgba.get(), size_t(w * h) * 4));
    return std::move(out.bytes);
}
} // namespace rig
} // namespace extras
