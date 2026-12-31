#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>

// Validate the serialized machine envelope without loading a session.
// The caller accounts for any trailing card, preview and journal footer.
namespace snapshot_reader {
// A load consumes the whole file at a safe point. Allocate once and
// expose no bytes until the entire read has succeeded.
struct Buffer {
    std::unique_ptr<std::uint8_t[]> storage;
    std::span<const std::uint8_t> bytes;
    bool read(std::ifstream &in) {
        bytes = {};
        const auto size = in.tellg();
        if (size < 0 || size > std::streamoff(512u << 20)) return false;
        const auto n = static_cast<std::size_t>(size);
        storage = std::make_unique_for_overwrite<std::uint8_t[]>(n);
        if (!in.seekg(0).read(reinterpret_cast<char *>(storage.get()), std::streamsize(n))) return false;
        bytes = {storage.get(), n};
        return true;
    }
};
inline bool readable(std::istream &in, std::uintmax_t bytes) {
    if (bytes < (32u << 20) + 28 || bytes >= (256u << 20)) return false;
    char magic[8], tag[8], end[8];
    std::uint32_t version;
    return in.seekg(0).read(magic, 8).read(reinterpret_cast<char *>(&version), 4).read(tag, 8) &&
           !std::memcmp(magic, "PS2STATE", 8) && version >= 4 && version <= 13 &&
           !std::memcmp(tag, "ee\0\0\0\0\0", 8) &&
           in.seekg(bytes - 8).read(end, 8) && !std::memcmp(end, "end\0\0\0\0", 8);
}
inline bool readable(const std::filesystem::path &file, std::uintmax_t bytes) {
    std::ifstream in(file, std::ios::binary);
    return readable(in, bytes);
}
} // namespace snapshot_reader
