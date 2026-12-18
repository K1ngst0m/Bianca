#include "disc.hpp"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
extern "C"
{
#include <libavutil/mem.h>
#include <libavutil/sha.h>
}
using std::runtime_error;

uint32_t le32(View b, size_t i)
{
    if (i > b.size() || b.size() - i < 4)
        throw runtime_error("truncated integer");
    return b[i] | (b[i + 1] << 8) | (b[i + 2] << 16) | (uint32_t(b[i + 3]) << 24);
}
std::string sha256(View b)
{
    auto ctx = av_sha_alloc();
    if (!ctx)
        throw std::bad_alloc();
    av_sha_init(ctx, 256);
    av_sha_update(ctx, b.data(), b.size());
    uint8_t result[32];
    av_sha_final(ctx, result);
    av_free(ctx);
    std::string out;
    for (auto byte : result)
    {
        constexpr auto digits = "0123456789abcdef";
        out += digits[byte >> 4];
        out += digits[byte & 15];
    }
    return out;
}
Extent Extent::slice(uint64_t pos, uint64_t count) const
{
    if (pos > size || count > size - pos)
        throw runtime_error("extent out of range");
    return { offset + pos, count };
}
Disc::Disc(const std::string& path)
    : raw(path, std::ios::binary)
{
    char magic[8];
    if (!raw.read(magic, 8))
        throw runtime_error("cannot read disc");
    raw.seekg(0, std::ios::end);
    Extent disc{ 0, uint64_t(raw.tellg()) };
    if (!memcmp(magic, "MComprHD", 8))
    {
        raw.close();
        chd_file* handle = nullptr;
        auto err = chd_open(path.c_str(), CHD_OPEN_READ, nullptr, &handle);
        if (err)
            throw runtime_error(chd_error_string(err));
        chd.reset(handle);
        auto h = chd_get_header(handle);
        if (h->unitbytes != 2048 || !h->hunkbytes)
            throw runtime_error("expected DVD sectors");
        cache.resize(h->hunkbytes);
        disc.size = h->logicalbytes;
    }
    auto pvd = load(disc.slice(16 * 2048, 2048));
    if (memcmp(pvd.data(), "\1CD001\1", 7))
        throw runtime_error("missing ISO9660 descriptor");
    auto record = [&](View b) { return disc.slice(2048ull * le32(b, 2), le32(b, 10)); };
    auto dir = load(record(View(pvd).subspan(156)));
    for (size_t i = 0; i < dir.size();)
    {
        size_t n = dir[i];
        if (!n)
        {
            i += 2048 - i % 2048;
            continue;
        }
        if (n > dir.size() - i || n < 34 || dir[i + 32] + 33u > n)
            throw runtime_error("bad ISO9660 record");
        auto b = View(dir).subspan(i, n);
        if (!(b[25] & 2))
        {
            std::string name((const char*)b.data() + 33, b[32]);
            files.emplace(name.substr(0, name.find(';')), record(b));
        }
        i += n;
    }
    index();
}
void Disc::read(Extent e, uint8_t* out)
{
    if (!chd)
    {
        raw.seekg(e.offset);
        if (!raw.read((char*)out, e.size))
            throw runtime_error("ISO read failed");
        return;
    }
    while (e.size)
    {
        auto id = e.offset / cache.size();
        if (cached != id)
        {
            auto err = chd_read(chd.get(), id, cache.data());
            if (err)
                throw runtime_error(chd_error_string(err));
            cached = id;
        }
        auto pos = e.offset % cache.size();
        auto n = std::min<uint64_t>(cache.size() - pos, e.size);
        memcpy(out, cache.data() + pos, n);
        out += n;
        e.offset += n;
        e.size -= n;
    }
}
Bytes Disc::load(Extent e)
{
    if (e.size > 256 * 1024 * 1024)
        throw runtime_error("resource too large");
    Bytes b(e.size);
    read(e, b.data());
    return b;
}
Extent Disc::find(const std::string& name) const
{
    auto it = files.find(name);
    if (it == files.end())
        throw runtime_error("missing file " + name);
    return it->second;
}
void Disc::index()
{
    auto pack = find("DATA.DAT");
    auto header = load(pack.slice(0, 2048));
    if (memcmp(header.data(), "EB2ChainDH", 10))
        throw runtime_error("unknown DATA.DAT format");
    auto table = load(pack.slice(2048, 64ull * le32(header, 16)));
    for (size_t i = 0; i < table.size(); i += 64)
    {
        const char* name = (const char*)table.data() + i;
        std::string key(name, std::find(name, name + 48, '\0'));
        auto entry = pack.slice(le32(table, i + 48), le32(table, i + 52));
        if (!files.emplace(key, entry).second)
            throw runtime_error("duplicate entry " + key);
    }
}
void Disc::probe()
{
    auto cfg = load(find("SYSTEM.CNF"));
    std::string cnf(cfg.begin(), cfg.end());
    if (cnf.find("cdrom0:\\SLPM_655.55;1") == std::string::npos)
        throw runtime_error("unrecognized boot");
    auto elf = load(find("SLPM_655.55"));
    if (elf.size() < 52 || memcmp(elf.data(), "\177ELF\1\1", 6) || elf[18] != 8)
        throw runtime_error("expected MIPS ELF");
    auto data = find("DATA.DAT");
    auto index = load(data.slice(0, 2048));
    auto count = le32(index, 16);
    std::cout << "{\"event\":\"disc\",\"format\":\"" << (chd ? "chd" : "iso")
              << "\",\"boot\":\"SLPM_655.55\",\"entry\":" << le32(elf, 24) << ",\"elf_sha256\":\"" << sha256(elf)
              << "\",\"index_sha256\":\"" << sha256(load(data.slice(0, 2048 + count * 64ull)))
              << "\",\"resources\":" << count << "}" << std::endl;
}
