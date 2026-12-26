#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string_view>

namespace companions {
// Message keys stay stable across the supported disc translations. Match
// by script position, never by comparing the player's translated text.
// None of these addresses contain dialogue, artwork or binary payloads.
inline unsigned response(std::string_view room, unsigned key) {
    // Some shared scripts are used by several floors, but have a party
    // reaction only on specific floors. An absent match remains silent.
    switch (key) {
    case 7822:
        if (room != "mhk1") return 0;
        break;
    case 21906:
        if (room != "dmb1") return 0;
        break;
    case 509496:
        if (room != "tcf1" &&
            room != "tcf7") return 0;
        break;
    case 510707:
        if (room != "dab1" &&
            room != "dab2a" &&
            room != "dab2b" &&
            room != "dab2c" &&
            room != "dab3" &&
            room != "dab4") return 0;
        break;
    case 510709:
        if (room != "daf1") return 0;
        break;
    case 515727:
        if (room != "dmb1") return 0;
        break;
    case 515737:
        if (room != "dmb1") return 0;
        break;
    case 516168:
        if (room != "teb1" &&
            room != "teb2" &&
            room != "teb3a" &&
            room != "teb3b" &&
            room != "teb3c" &&
            room != "teb3d" &&
            room != "tezf1" &&
            room != "tezf2" &&
            room != "tezf3" &&
            room != "tezf4") return 0;
        break;
    case 521898:
        if (room != "ddb2" &&
            room != "ddb3a") return 0;
        break;
    case 530095:
        if (room != "xdf1a") return 0;
        break;
    case 531005:
        if (room != "xdf1a") return 0;
        break;
    case 531019:
        if (room != "xdf1a") return 0;
        break;
    case 531035:
        if (room != "xdf1a") return 0;
        break;
    case 531047:
        if (room != "xdf1a") return 0;
        break;
    case 531062:
        if (room != "xdf1a") return 0;
        break;
    case 531074:
        if (room != "xdf1a") return 0;
        break;
    case 531112:
        if (room != "xdf1a") return 0;
        break;
    case 531125:
        if (room != "xdf1a") return 0;
        break;
    case 531137:
        if (room != "xdf1a") return 0;
        break;
    case 531149:
        if (room != "xdf1a") return 0;
        break;
    case 531161:
        if (room != "xdf1a") return 0;
        break;
    case 531186:
        if (room != "xdf1a") return 0;
        break;
    case 531199:
        if (room != "xdf1a") return 0;
        break;
    case 531211:
        if (room != "xdf1a") return 0;
        break;
    case 531223:
        if (room != "xdf1a" &&
            room != "xdf2") return 0;
        break;
    case 531235:
        if (room != "xdf3") return 0;
        break;
    case 531261:
        if (room != "xdf1a") return 0;
        break;
    case 531274:
        if (room != "xdf2") return 0;
        break;
    case 531286:
        if (room != "xdf1a") return 0;
        break;
    case 531298:
        if (room != "xdf1a") return 0;
        break;
    case 531311:
        if (room != "xdf1a") return 0;
        break;
    case 531323:
        if (room != "xdf1a") return 0;
        break;
    case 531336:
        if (room != "xdout") return 0;
        break;
    case 531349:
        if (room != "xdout") return 0;
        break;
    case 531362:
        if (room != "xdout") return 0;
        break;
    case 999157:
        if (room != "xdf2") return 0;
        break;
    }
    struct Run { unsigned disc, cartridge, count; };
    static constexpr Run ranges[] = {
#include "reply_ranges.inc"
    };
    auto it = std::upper_bound(std::begin(ranges), std::end(ranges), key,
                               [](unsigned id, const Run &r) { return id < r.disc; });
    if (it == std::begin(ranges))
        return 0;
    const auto &r = *--it;
    return key - r.disc < r.count ? r.cartridge + (key - r.disc) : 0;
}
} // namespace companions
