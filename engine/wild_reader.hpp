#pragma once
#include "wild.hpp"
#include "memory.hpp"
namespace bianca::detail {
inline std::optional<WildAtlas> wildAtlas(Memory m, Era era) {
    auto table = m.word(0x70479c), chances = m.word(0x704794), areas = m.word(0x704790);
    if (areas < 0x480000 || areas > m.bytes.size() - 0x2bc4 || m.word(areas - 32) != 0x52504e45 ||
        chances != areas + 0x1c24 || table != chances + 80)
        return {};
    WildAtlas w{};
    constexpr unsigned begin[] = {0, 26, 110, 280};
    for (unsigned age = 0; age < 3; ++age) {
        for (unsigned j = begin[age]; j < begin[age + 1]; ++j) {
            unsigned p = table + j * 14;
            auto key = m.string(p, 10, true);
            if (key == "0")
                break;
            unsigned pool = m.half(p + 10);
            if (key.empty() || (pool != 99 && pool >= w.pools.size()))
                return {};
            w.rooms[age].push_back({std::string(key), pool, m.half(p + 12)});
        }
    }
    w.maps = m.read<decltype(w.maps)>(0x6b4c30);
    for (unsigned j = 0; j < w.ground.size(); ++j) {
        auto p = 0x6b5130 + 8 * j;
        auto &g = w.ground[j];
        g = {m.read<std::array<char, 3>>(p + 1), m.bytes[p + 5], m.bytes[p + 6]};
        if (!g.tag[0] || g.rate > 9)
            return {};
    }
    for (auto &bank : w.rates)
        for (auto &rate : bank) {
            auto n = m.half(chances), d = m.half(chances + 2);
            if (!d && n)
                return {};
            rate = d ? float(n) / d : 0;
            chances += 4;
        }
    for (unsigned j = 0; j < w.pools.size(); ++j) {
        unsigned p = areas + 82 * j, index = m.half(p + 6);
        if (m.half(p) != j || index >= 8)
            return {};
        auto factor = m.read<float>(0x6b4c10 + index * 4);
        if (!(factor > 0 && factor <= 2))
            return {};
        w.pools[j] = {m.half(p + 2), factor};
    }
    constexpr unsigned root = 0x7474d0;
    auto &s = w.state;
    s.enabled = m.bytes[root];
    s.scriptEnabled = m.bytes[0x7adffb];
    s.pending = m.bytes[root + 496] || m.bytes[root + 497];
    s.extra = m.bytes[root + 480];
    s.level = m.word(0x788178);
    s.phase = m.word(0x70552c);
    s.steps = m.word(root + 440);
    s.repel = m.word(root + 456);
    s.slow = m.word(root + 464);
    s.fast = m.word(root + 468);
    if (auto id = m.word(root + 432); id < w.pools.size())
        s.lastPool = id;
    if (auto id = m.word(root + 484); id < w.pools.size())
        s.overridePool = id;
    w.roomPath = m.word(0x7042e8) == 1;
    if (w.roomPath)
        w.current = w.room(era, m.string(0x8271cc, 19, true), s.overridePool);
    else if (m.word(0x7042e8) == 2)
        w.current = w.world(era, m.worldLayer(), m.string(0x7ace10, 16, true), s.overridePool);
    return w;
}
} // namespace bianca::detail
