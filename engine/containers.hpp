#pragma once
#include "treasure.hpp"
#include "../tools/scene_data.hpp"
#include <filesystem>
#include <fstream>
#include <map>

namespace bianca::local {
// Read object registrations from the player's own local archive. No script
// instructions or guest pointers survive this pass.
template<class Visit>
inline void containers(const std::filesystem::path &disc, std::string_view language, Visit visit) {
    const uint64_t base = 2048ull * (language == "zh" ? 105704 : language == "ar" ? 1244688 : 629992);
    std::ifstream in(disc, std::ios::binary);
    auto read = [&](uint64_t offset, unsigned n) {
        std::vector<uint8_t> bytes(n);
        if (!in.seekg(base + offset).read(reinterpret_cast<char*>(bytes.data()), n))
            throw std::runtime_error("Truncated disc archive");
        return bytes;
    };
    auto head = read(0, 2048);
    if (!begins(head, "EB2ChainDH") || number(head, 16) != 3499)
        throw std::runtime_error("Unknown disc archive");
    auto directory = read(2048, 3499*64);
    for (unsigned i = 0; i < directory.size(); i += 64) {
        auto name = reinterpret_cast<const char *>(directory.data()+i);
        std::string_view key(name, std::find(name,name+48,'\0')-name);
        if ((!key.starts_with("DATA/FIELD/") && !key.starts_with("DATA/MAP/")) || !key.ends_with(".chaindata.lz")) continue;
        key.remove_prefix(key.find_last_of('/')+1);
        key.remove_suffix(std::string_view(".chaindata.lz").size());
        auto pos = key.rfind('_');
        if (key.empty() || (pos != key.npos && (key.substr(pos) == "_blk" ||
            key.find_first_not_of("0123456789",pos+1) == key.npos))) continue;
        auto n = number(directory,i+52);
        if (!n || n > 32u<<20) continue;
        auto data = inflate(read(number(directory,i+48), n));
        auto script = member(data, "ACST", language == "it" && key == "soout");
        Program program;
        if (script.empty() || !program.load(script)) continue;
        for (const auto &op : program.instructions()) {
            auto item = Treasure::read(op);
            if (!item || item->object >= program.objects().size()) continue;
            auto &object = program.objects()[item->object];
            if (object.kind == ScriptObject::Kind::prop) visit(key, object, *item);
        }
    }
}
}

namespace bianca::local {
struct Box {
    std::string area;
    Treasure prize;
};
using Directory = std::map<unsigned,Box>;
inline Directory chestDirectory(const std::filesystem::path &disc, std::string_view language) {
    Directory result;
    containers(disc,language,[&](std::string_view area, const ScriptObject &prop, Treasure prize) {
        // Exclude drawers, pots and the eight props with one scripted ship flag.
        if (prop.shape != "t_box1a" || prize.claimed.bit == 92) return;
        result.try_emplace(prize.claimed.bit, Box{std::string(area),prize});
    });
    return result;
}
}
