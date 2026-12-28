#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>

// Validate the serialized machine envelope without loading a session.
// The caller accounts for any trailing card, preview and journal footer.
namespace snapshot_reader {
inline bool readable(const std::filesystem::path &file, std::uintmax_t bytes) {
    if (bytes < (32u << 20) + 28 || bytes >= (256u << 20)) return false;
    std::ifstream in(file, std::ios::binary);
    char magic[8], tag[8], end[8];
    std::uint32_t version;
    return in.read(magic, 8).read(reinterpret_cast<char *>(&version), 4).read(tag, 8) &&
           !std::memcmp(magic, "PS2STATE", 8) && version >= 4 && version <= 13 &&
           !std::memcmp(tag, "ee\0\0\0\0\0", 8) &&
           in.seekg(bytes - 8).read(end, 8) && !std::memcmp(end, "end\0\0\0\0", 8);
}
} // namespace snapshot_reader
