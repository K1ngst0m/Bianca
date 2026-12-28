#pragma once
#include <atomic>
#include <array>
#include <mutex>
#include <string>
#include <vector>
#include <utility>

namespace almanac {
struct Monster {
    std::string name, drop;
    unsigned hp, mp, attack, defence, agility, experience, gold, loot, join, owned;
};
struct Area {
    std::string name;
    int realm = -1;
    unsigned opened{}, remaining{}, conditional{}, traps{};
};
struct Page {
    std::vector<Monster> creatures;
    std::vector<Area> regions;
    std::array<std::array<unsigned char,32>,3> explored{};
    bool indexed{}, valid{}, recruited{};
};
inline std::atomic<bool> requested{}, ready{};
inline Page snapshot;
inline std::mutex lock;
}
