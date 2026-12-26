#pragma once
#include "../iop/mcfs.hpp"
#include "extensions.hpp"
#include <algorithm>

namespace bianca::native {
inline unsigned number(std::string_view name) {
    if (name.size() != 15 || !name.starts_with("BISLPM-65555-") || name[13] < '0' || name[13] > '4' ||
        name[14] < '0' || name[14] > '9')
        return 0;
    unsigned slot = 10 * (name[13] - '0') + name[14] - '0';
    return slot <= 42 ? slot : 0;
}
using Blob = std::vector<uint8_t>;
inline bool adventure(ps2::iop::mcfs::Card &card, const std::string &name, ps2::iop::mcfs::Entry &file,
                      Blob &body) {
    std::string why;
    auto path = name + "/" + name;
    return number(name) && card.find(path, file, why) && !file.folder() && file.length == 0x15bb0 &&
           card.read(path, body, why) && body.size() == file.length && body[4] == 100 && !body[5] &&
           !body[6] && !body[7] && std::find(body.begin() + 9, body.begin() + 18, 0) != body.begin() + 18 &&
           std::find(body.begin() + 40, body.begin() + 72, 0) != body.begin() + 72;
}
inline bool extract(const Blob &bytes, unsigned slot, Blob &body) {
    if (bytes.empty() || slot < 1 || slot > 42)
        return false;
    ps2::iop::mcfs::Card card(bytes.data(), bytes.size());
    ps2::iop::mcfs::Entry file;
    std::string name = "BISLPM-65555-";
    name += char('0' + slot / 10);
    name += char('0' + slot % 10);
    return card.ok() && adventure(card, name, file, body);
}
} // namespace bianca::native
