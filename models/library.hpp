#pragma once
#include "pack.hpp"
#include "../../pc/cartridge.hpp"
#include <algorithm>

namespace ps2::gs::model {
// Six descriptors at the end of the GPU table. Slots 1-4 belong to a
// user-selected outfit. Slots 5 and 6 are separate, optional resident rigs.
inline void install(std::vector<Word> &tables) {
    std::array<Word, 18> slots{};
    auto add = [&](const auto &path, Mesh &asset, unsigned target, size_t first, size_t words) {
        load(path, tables, asset, target);
        if (asset.target) {
            std::copy_n(tables.end() - 12, words, slots.begin() + first);
            tables.resize(tables.size() - 12);
        }
    };
    mesh = {};
    if (auto path = os::env("BIANCA_MODEL"); !path.empty())
        add(os::path(path), mesh, adultNormal, 0, 12);
    const auto folder = companions::companionFolder();
    for (unsigned i = 0; i < 2; ++i) {
        daughter[i] = {};
        auto file = folder / (i ? "debora-adult.bmodel" : "debora-young.bmodel");
        std::error_code ec;
        if (!folder.empty() && std::filesystem::is_regular_file(file, ec) && companions::library())
            add(file, daughter[i], deboraYoung + i, 12 + 3 * i, 3);
    }
    companions::fieldRigs = daughter[0].target || daughter[1].target;
    if (companions::fieldRigs || mesh.target)
        tables.insert(tables.end(), slots.begin(), slots.end());
}
} // namespace ps2::gs::model
