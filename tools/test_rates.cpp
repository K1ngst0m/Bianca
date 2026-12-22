// c++ -std=c++20 tools/test_rates.cpp -o test_rates
#include "../pc/rates.hpp"
#include <algorithm>
#include <cassert>

int main() {
    using namespace rates;
    assert(parse("1") == normal && parse("max") == maximum);
    for (auto invalid : {"", "-1", "0.3", "1x", "2.0", "3", "100%", "Max"})
        assert(parse(invalid) == choices.size());

    // Quarter units per winning bucket, independent of the helper's bit shifts.
    constexpr unsigned quarters[]{0, 1, 2, 4, 8, 16, 32, 64};
    static_assert(std::size(quarters) == maximum);
    for (unsigned i = 0; i <= maximum; ++i) {
        assert(parse(choices[i]) == i);
        assert(reward(i, 0, 0, 1, 1) == 0);
        assert(reward(i, 1, 0, 2, 2) == 1);
        assert(reward(i, 5, 0, 4, 2) == 5);
        for (unsigned winners : {1u, 2u}) {
            for (unsigned range = 4; range <= 4096; range *= 2) {
                unsigned hits = 0;
                for (unsigned draw = 0; draw < range * 4; ++draw) {
                    unsigned r = draw % range;
                    auto result = reward(i, r, draw / range, range, winners);
                    assert(result < range);
                    if (i == normal) assert(result == r);
                    hits += result < winners;
                }
                assert(hits == (i == maximum ? range * 4 : std::min(range * 4, winners * quarters[i])));
            }
        }
        unsigned hits = 0;
        auto bits = [](float f) { return std::bit_cast<unsigned>(f); };
        for (unsigned roll = 0; roll < 100; ++roll)
            for (unsigned q = 0; q < 4; ++q)
                hits += encounter(i, roll <= 9, bits(9.5f), bits(roll), q);
        assert(hits == (i == maximum ? 400u : std::min(400u, 10 * quarters[i])));
        assert(!encounter(i, false, bits(-1), bits(2), 0));
    }
}
