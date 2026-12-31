// c++ -std=c++20 -O1 tools/test_textures.cpp -o test_textures
// No disc or texture pack required. Images are generated here.
#include "../pc/texture_pack.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>

using namespace texture_pack;

static void hashes() {
    // The reference buffer and results of xxHash's own tests.
    std::vector<std::uint8_t> data(2400);
    std::uint64_t seed = 2654435761ull;
    for (auto &byte : data) byte = static_cast<std::uint8_t>(seed >> 56), seed *= 11400714785074694797ull;
    const std::pair<unsigned, std::uint64_t> expected[] = {
        {24, 0xa3fe70bf9d3510ebull}, {48, 0x397da259ecba1f11ull}, {80, 0xbcdefbbb2c47c90aull},
        {195, 0xcd94217ee362ec3aull}, {403, 0xcdeb804d65c6dea4ull}, {512, 0x617e49599013cb6bull},
        {2048, 0xdd59e2c3a5f038e0ull}, {2240, 0x6e73a90539cf2948ull}, {2367, 0xcb37aeb9e5d361edull}};
    for (const auto &[size, value] : expected) assert(xxh3::hash(data.data(), size) == value);
}

static void names() {
    Name n;
    assert(parse("abc-1f-5a13", n) && n.texture == 0xabc && n.palette == 0x1f && n.bits == 0x5a13);
    assert(parse("00000000000ABCDE-5a00", n) && n.texture == 0xabcde && n.palette == 0 && n.bits == 0x5a00);
    for (const char *bad : {"", "abc", "abc-", "-abc", "abc-1f-5a13-mip1", "abc-1f-5a13-1", "readme-1", "abc-123456789",
                            "11112222333344445-1"})
        assert(!parse(bad, n));
}

static std::vector<std::uint8_t> file(std::uint32_t width, std::uint32_t height, std::uint32_t code,
                                      std::initializer_list<std::uint8_t> block) {
    std::vector<std::uint8_t> out(128);
    const auto put = [&](std::size_t at, std::uint32_t v) { std::memcpy(out.data() + at, &v, 4); };
    put(0, 0x20534444), put(12, height), put(16, width), put(80, 4), put(84, code);
    for (std::uint32_t i = 0; i < ((width + 3) / 4) * ((height + 3) / 4); ++i) out.insert(out.end(), block);
    return out;
}

static void images() {
    Image image;
    // Two endpoints, red and blue, and a row of each of the four colors.
    const auto bc1 = file(6, 5, 0x31545844, {0x00, 0xf8, 0x1f, 0x00, 0x00, 0x55, 0xaa, 0xff});
    assert(dds(bc1, image) && image.width == 6 && image.height == 5 && image.pixels.size() == 30);
    assert(image.pixels[0] == 0xff0000ff && image.pixels[6] == 0xffff0000 && image.pixels[12] == 0xff5500aa &&
           image.pixels[18] == 0xffaa0055 && image.pixels[29] == 0xff0000ff);
    // The alpha of the console is kept: 128 stands for opaque.
    const auto bc3 = file(4, 4, 0x35545844, {128, 128, 0, 0, 0, 0, 0, 0, 0xe0, 0x07, 0xe0, 0x07, 0, 0, 0, 0});
    assert(dds(bc3, image) && std::all_of(image.pixels.begin(), image.pixels.end(), [](auto v) { return v == 0x8000ff00; }));
    auto cut = bc3;
    cut.pop_back();
    assert(!dds(cut, image));
    cut.resize(40);
    assert(!dds(cut, image) && !dds({}, image));
    assert(!dds(file(4, 4, 0x12345678, {0}), image));
}

static void sizes() {
    Image image{64, 32, std::vector<std::uint32_t>(64 * 32, 0x80402010)};
    auto l = levels(image, 16, 8);
    assert(l.shift == 2 && l.words.size() == 64 * 32 + 32 * 16 + 16 * 8);
    assert(std::all_of(l.words.begin(), l.words.end(), [](auto v) { return v == 0x80402010; }));
    // A scale between two powers of two uses the lower one. Eight is the largest.
    assert(levels({30, 30, std::vector<std::uint32_t>(900)}, 8, 8).shift == 1);
    assert(levels({256, 256, std::vector<std::uint32_t>(65536)}, 8, 8).shift == 3);
    // A clear pixel leaves no dark edge beside a colored one.
    assert(resized({2, 1, {0x800000ff, 0x00000000}}, 1, 1).pixels[0] == 0x400000ff);
}

static void edges() {
    // A green square with a black column at its right end, on a clear ground.
    std::vector<std::uint32_t> original(64);
    for (int y = 2; y < 6; ++y)
        for (int x = 2; x < 6; ++x) original[y * 8 + x] = x == 5 ? 0x80000000 : 0x8000c800;
    Image image{32, 32, std::vector<std::uint32_t>(1024)};
    for (int i = 0; i < 1024; ++i) image.pixels[i] = original[i / 128 * 8 + i % 32 / 4];
    const auto clean = image.pixels;
    image.pixels[9 * 32 + 7] = 0x08000000;  // a faint texel outside
    image.pixels[8 * 32 + 8] = 0x80001000;  // darkened by its clear neighbors
    image.pixels[8 * 32 + 7] = 0x00000000;
    image.pixels[8 * 32 + 11] = 0x30000000; // a hole in this block makes it an edge
    auto expected = clean;
    expected[8 * 32 + 11] = 0;
    cut_out(image, original, 8, 8);
    assert(image.pixels == expected);
    // A glow keeps all of its texels, and so does an image without a clear texel.
    for (const auto alpha : {0x20000000u, 0x80000000u}) {
        Image soft{16, 16, std::vector<std::uint32_t>(256, 0x10000000)};
        const auto before = soft.pixels;
        cut_out(soft, std::vector<std::uint32_t>(64, alpha), 8, 8);
        assert(soft.pixels == before);
    }
}

static void folders() {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("bianca-textures-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "a" / "b");
    const auto write = [&](const fs::path &name, const std::vector<std::uint8_t> &bytes) {
        std::ofstream(root / name, std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    };
    write("1-2-3.dds", file(16, 16, 0x31545844, {0x00, 0xf8, 0x1f, 0x00, 0, 0, 0, 0}));
    write(fs::path("a") / "b" / "4-5.png", {1, 2, 3});
    write("notes-1.txt", {});
    write("hero.png", {});
    std::vector<std::pair<Name, fs::path>> found;
    assert(scan(root, [&](const Name &n, const fs::path &p) { return found.emplace_back(n, p), true; }) == 2);
    assert(scan(root / "missing", [](const Name &, const fs::path &) { return true; }) == 0);
    {
        Loader loader;
        loader.start([](const fs::path &, Image &) { return false; });
        for (std::uint32_t i = 0; i < 2; ++i) loader.ask({i, found[i].second, 8, 8, {}});
        for (int left = 2; left;) {
            Loader::Result r;
            if (!loader.take(r)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            const bool image = found[r.id].second.extension() == ".dds";
            assert(r.image.words.size() == (image ? 16u * 16 + 8 * 8 : 0));
            --left;
        }
    }
    fs::remove_all(root);
}

int main() {
    hashes();
    names();
    images();
    sizes();
    edges();
    folders();
    std::puts("texture packs passed");
}
