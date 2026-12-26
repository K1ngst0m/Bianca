#pragma once
#include <cstdint>
#include <fstream>
#include <libchdr/chd.h>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;
using View = std::span<const uint8_t>;
uint32_t le32(View, size_t);
std::string sha256(View);

struct Extent
{
    uint64_t offset, size;
    Extent slice(uint64_t pos, uint64_t count) const;
};
class Disc
{
    std::ifstream raw;
    std::unique_ptr<chd_file, decltype(&chd_close)> chd{ nullptr, chd_close };
    Bytes cache;
    uint64_t cached = UINT64_MAX;
    std::map<std::string, Extent> files;
    void index();

public:
    explicit Disc(const std::string& path);
    void read(Extent, uint8_t*);
    Bytes load(Extent);
    Extent find(const std::string&) const;
    const auto& members() const { return files; }
    void probe();
};
