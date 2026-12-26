#pragma once
#include "../engine/party.hpp"

// Author-owned data. The host supplies the location and the story marker.
namespace example {
inline auto packs() {
    using namespace bianca::party;
    Pack guild{1, "guild", {}, {{"guild.scout", "guild.coat", "guild.run", "guild.face", {2, 3}}}, {}};
    Pack route{1,
               "route",
               {"guild"},
               {},
               {{"route.trail",
                 "guild.scout",
                 "hill",
                 "route.open",
                 10,
                 {"The trail has 12 markers.", "\u9053\u3057\u308b\u3079\u306f12\u500b\u3002",
                  "\u8def\u4e0a\u670912\u4e2a\u8def\u6807\u3002",
                  "\u0647\u064f\u0646\u0627\u0643 12 \u0639\u0644\u0627\u0645\u0629"}},
                {"route.watch", "guild.scout", "hill", "", 1, {"Look for a path."}}}};
    return std::array{route, guild};
}
} // namespace example
