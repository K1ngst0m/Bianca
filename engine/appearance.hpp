#pragma once
#include "program.hpp"

namespace bianca {
// A costume describes an appearance. It cannot identify the speaker or
// distinguish two residents using the same model.
struct Appearance {
    std::string_view role, costume{};
    constexpr explicit operator bool() const { return !role.empty(); }
    static constexpr Appearance of(unsigned model) {
        switch (model) {
        case 0:
        case 64:
            return {"hero"};
        case 49:
            return {"hero", "captive"};
        case 53:
            return {"hero", "statue"};
        case 63:
            return {"hero", "child"};
        case 122:
            return {"hero", "royal"};
        case 50:
            return {"henry", "child"};
        case 51:
            return {"henry"};
        case 73:
            return {"henry", "captive"};
        case 100:
            return {"henry", "traveler"};
        case 52:
            return {"maria"};
        case 88:
            return {"maria", "captive"};
        case 54:
            return {"father", "royal"};
        case 65:
            return {"father"};
        case 119:
            return {"father", "alternate"};
        case 128:
            return {"father", "past"};
        case 55:
            return {"bianca", "wedding"};
        case 56:
            return {"bianca", "statue"};
        case 66:
            return {"bianca", "child"};
        case 67:
            return {"bianca"};
        case 111:
            return {"bianca", "veilA"};
        case 112:
            return {"bianca", "veilB"};
        case 57:
            return {"flora", "wedding"};
        case 58:
            return {"flora", "statue"};
        case 74:
            return {"flora"};
        case 86:
            return {"flora", "child"};
        case 59:
            return {"martha", "robe"};
        case 60:
            return {"martha"};
        case 61:
            return {"wagon"};
        case 62:
            return {"horse", "wagon"};
        case 68:
            return {"son", "gold"};
        case 69:
            return {"son", "blue"};
        case 70:
            return {"daughter", "gold"};
        case 71:
            return {"daughter", "blue"};
        case 72:
            return {"sancho"};
        case 29:
            return {"dale"};
        case 32:
            return {"fairyQueen"};
        case 42:
            return {"snowQueen"};
        case 77:
            return {"desertQueen"};
        case 79:
            return {"ludman"};
        case 85:
            return {"medalKing"};
        case 117:
            return {"tark"};
        case 118:
            return {"puon"};
        case 180:
            return {"ship"};
        case 181:
            return {"carpet"};
        case 182:
            return {"skyCastle"};
        case 213:
            return {"sabrecat", "cub"};
        case 214:
            return {"sabrecat"};
        case 1:
            return {"man"};
        case 2:
        case 103:
        case 105:
        case 127:
            return {"woman"};
        case 3:
        case 104:
            return {"matron"};
        case 4:
        case 124:
            return {"elderlyMan"};
        case 5:
        case 125:
            return {"elderlyWoman"};
        case 6:
            return {"boy"};
        case 7:
            return {"girl"};
        case 8:
        case 9:
        case 106:
            return {"merchant"};
        case 10:
            return {"bruiser"};
        case 11:
            return {"sailor"};
        case 12:
            return {"captain"};
        case 13:
        case 14:
        case 15:
        case 89:
        case 102:
            return {"prisoner"};
        case 16:
        case 115:
            return {"soldier"};
        case 17:
            return {"warrior"};
        case 18:
            return {"priest"};
        case 19:
            return {"nun"};
        case 20:
            return {"mother"};
        case 21:
        case 126:
            return {"dancer"};
        case 22:
            return {"hostess"};
        case 23:
            return {"bartender"};
        case 24:
        case 75:
            return {"farmer"};
        case 25:
        case 107:
            return {"bard"};
        case 26:
            return {"scholar"};
        case 27:
            return {"minister"};
        case 28:
            return {"king"};
        case 30:
            return {"queen"};
        case 31:
            return {"fairy"};
        case 33:
        case 113:
            return {"dog"};
        case 34:
            return {"cat"};
        case 35:
            return {"horse"};
        case 36:
        case 37:
            return {"skyResident"};
        case 38:
            return {"coffin"};
        case 39:
        case 40:
            return {"baby"};
        case 41:
        case 121:
            return {"dragon"};
        case 43:
            return {"dwarf"};
        case 44:
            return {"bandit"};
        case 45:
            return {"ghost"};
        case 46:
            return {"skeleton"};
        case 47:
            return {"fish"};
        case 48:
            return {"flame"};
        case 76:
        case 82:
            return {"elder"};
        case 78:
            return {"noble"};
        case 80:
            return {"cook"};
        case 81:
            return {"oracle"};
        case 83:
            return {"monsterKeeper"};
        case 84:
            return {"guardCaptain"};
        case 87:
            return {"spookz"};
        case 90:
            return {"sack"};
        case 91:
            return {"chest"};
        case 92:
            return {"crow"};
        case 93:
            return {"rock"};
        case 94:
        case 95:
        case 96:
        case 97:
        case 98:
        case 99:
            return {"slime"};
        case 108:
            return {"townsman"};
        case 109:
            return {"gull"};
        case 110:
            return {"stretcher"};
        case 114:
            return {"villager"};
        case 116:
            return {"skyElder"};
        case 120:
            return {"statue"};
        case 123:
            return {"cloak"};
        case 190:
            return {"book"};
        }
        if (model == 101 || (model >= 201 && model <= 267) || (model >= 301 && model <= 320))
            return {"monster"};
        return {};
    }
};

// Resident creation uses the descriptor's definition. In two ranges its
// numbering differs from the field model table. Three selectors consult the
// saved cast at spawn time, independent of today's visible party order.
struct Resident {
    std::optional<unsigned> model, guest, record;
    constexpr Appearance appearance() const { return model ? Appearance::of(*model) : Appearance{}; }
    static constexpr std::optional<Resident> read(const ScriptObject &o) {
        if (o.kind != ScriptObject::Kind::resident)
            return {};
        auto d = o.definition;
        if (d >= 350 && d <= 352)
            return Resident{{}, d - 350, {}};
        if (d >= 251 && d < 270)
            d += 50;
        else if (d >= 270 && d < 300)
            d -= 19;
        return Resident{d, {}, {}};
    }
};
} // namespace bianca
