#pragma once
// Archive members never become paths on the host. Only the verified image is parsed.
#include <7z.h>
#include <7zCrc.h>
#include <7zFile.h>
#include <cstddef>
#include <cstdlib>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>
#include <stdexcept>
#ifdef _WIN32
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#endif

namespace extras {
using File = std::filesystem::path;
using Bytes = std::vector<uint8_t>;
using View = std::span<const uint8_t>;
inline constexpr size_t imageSize = 128u << 20, trimmedSize = 96u << 20;
inline void require(bool ok, const char *error) {
    if (!ok)
        throw std::runtime_error(error);
}

inline std::string digest(View src) {
    uint8_t out[32];
#ifdef _WIN32
    BCRYPT_ALG_HANDLE alg{};
    require(!BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0), "Cannot open SHA-256.");
    BCRYPT_HASH_HANDLE hash{};
    bool ok = src.size() <= UINT32_MAX &&
              !BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) &&
              !BCryptHashData(hash, const_cast<uint8_t *>(src.data()), ULONG(src.size()), 0) &&
              !BCryptFinishHash(hash, out, sizeof(out), 0);
    if (hash)
        BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    require(ok, "Cannot verify SHA-256.");
#else
    require(EVP_Digest(src.data(), src.size(), out, nullptr, EVP_sha256(), nullptr) == 1, "Cannot verify SHA-256.");
#endif
    std::string text;
    const char *digits = "0123456789abcdef";
    for (uint8_t n : out) {
        text.push_back(digits[n >> 4]);
        text.push_back(digits[n & 15]);
    }
    return text;
}

inline Bytes readFile(const File &source, size_t limit, size_t minimum = 1) {
    require(std::filesystem::is_regular_file(source), "Expected a regular file.");
    auto size = std::filesystem::file_size(source);
    require(size >= minimum && size <= limit, "Unexpected file size.");
    Bytes bytes(size);
    std::ifstream in(source, std::ios::binary);
    require(bool(in.read(reinterpret_cast<char *>(bytes.data()), size)) && in.peek() == EOF,
            "Cannot read the complete file.");
    return bytes;
}

// The SDK may allocate a solid block or a compressed header before reporting sizes.
struct Memory {
    ISzAlloc api{allocate, release};
    mutable size_t available = 320u << 20;
    struct alignas(std::max_align_t) Block { size_t size; };
    static void *allocate(ISzAllocPtr api, size_t n) {
        auto &left = reinterpret_cast<const Memory *>(api)->available;
        if (!n || n > left || n + sizeof(Block) > left)
            return nullptr;
        auto *p = static_cast<Block *>(std::malloc(n + sizeof(Block)));
        if (!p)
            return nullptr;
        left -= (p->size = n + sizeof(Block));
        return p + 1;
    }
    static void release(ISzAllocPtr api, void *p) {
        if (p) {
            auto *b = static_cast<Block *>(p) - 1;
            reinterpret_cast<const Memory *>(api)->available += b->size;
            std::free(b);
        }
    }
};

struct Archive {
    Memory memory;
    CFileInStream stream{};
    CSzArEx table{};
    Byte *output{};
    bool open{};
    Archive() { SzArEx_Init(&table); }
    Archive(const Archive &) = delete;
    ~Archive() {
        Memory::release(&memory.api, output);
        SzArEx_Free(&table, &memory.api);
        if (open)
            File_Close(&stream.file);
    }
    Bytes image(const File &path) {
        static const bool ready = [] { CrcGenerateTable(); return true; }();
        (void)ready;
        FileInStream_CreateVTable(&stream);
#ifdef _WIN32
        open = InFile_OpenW(&stream.file, path.c_str()) == 0;
#else
        open = InFile_Open(&stream.file, path.c_str()) == 0;
#endif
        require(open, "Cannot open the selected archive.");
        Bytes buffer(1 << 16);
        CLookToRead2 input{};
        LookToRead2_CreateVTable(&input, false);
        input.buf = buffer.data();
        input.bufSize = buffer.size();
        input.realStream = &stream.vt;
        LookToRead2_INIT(&input)
        auto alloc = &memory.api;
        require(SzArEx_Open(&table, &input.vt, alloc, alloc) == SZ_OK && table.NumFiles <= 2048,
                "Select an unencrypted .7z archive or use a plain .nds file.");
        UInt32 selected = UINT32_MAX;
        for (UInt32 i = 0; i < table.NumFiles; ++i) {
            if (SzArEx_IsDir(&table, i))
                continue;
            UInt16 name[1024]{};
            auto len = SzArEx_GetFileNameUtf16(&table, i, nullptr);
            require(len > 0 && len <= 1024, "Invalid archive member name.");
            SzArEx_GetFileNameUtf16(&table, i, name);
            if (len < 5 || name[len - 5] != '.' || (name[len - 4] | 32) != 'n' ||
                (name[len - 3] | 32) != 'd' || (name[len - 2] | 32) != 's')
                continue;
            require(selected == UINT32_MAX, "Choose a single DS image.");
            const auto length = SzArEx_GetFileSize(&table, i);
            require(length >= trimmedSize && length <= imageSize, "The DS image is not the expected size.");
            selected = i;
        }
        require(selected != UINT32_MAX, "The archive has no DS image.");
        UInt32 index = UINT32_MAX;
        size_t size{}, at{}, n{};
        require(SzArEx_Extract(&table, &input.vt, selected, &index, &output, &size, &at, &n,
                               alloc, alloc) == SZ_OK && n >= trimmedSize && n <= imageSize && at <= size &&
                    n <= size - at,
                "Cannot unpack the DS image. Try a plain .nds file.");
        return {output + at, output + at + n};
    }
};

struct Cartridge {
    Bytes data;
    bool us{}, korean{};
    explicit Cartridge(const File &source) {
        require(std::filesystem::is_regular_file(source) && std::filesystem::file_size(source) <= 192u << 20,
                "Select your DS .nds file or a .7z archive.");
        auto ext = source.extension().u8string();
        data = (ext == u8".7z" || ext == u8".7Z") ? Archive().image(source) : readFile(source, imageSize, trimmedSize);
        auto hash = digest(data);
        us = hash == "c042d82f33e7b0a8a58f72ff8534a9444cee67bdbd383cf6c6b2942de46dd974";
        if (us || hash == "dc30e64bebbc1f79f71082508aed0b88a13de8c53637dbc92b08519f183c0a5d")
            return;
        // Copies of the Korean patch differ only in the padding after the
        // length in their header. Compare the part which holds data.
        size_t used = 0;
        for (int i = 3; i >= 0; --i)
            used = used << 8 | data[128 + i];
        korean = used >= trimmedSize && used <= data.size() &&
                 digest(View(data).first(used)) == "1649f2bbd4427d59d7bbb8c770cb7a8bf30dc1d713b005c7f134d664832e8d60";
        require(korean, "Use an unmodified US or Japanese Dragon Quest V DS image or the Korean patch.");
    }
};
} // namespace extras
