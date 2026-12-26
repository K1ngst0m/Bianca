#include "../engine/sidecar.hpp"
#include "party_example.hpp"
#include <openssl/sha.h>
#include <fstream>
#include <stdexcept>
#include <cstdio>
#include <cstdlib>
#include <chrono>

using namespace bianca::party;
namespace fs = std::filesystem;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "failure at %d\n", __LINE__);                                               \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (false)
namespace {
std::string hash(std::span<const uint8_t> bytes) {
    uint8_t digest[32];
    CHECK(SHA256(bytes.data(), bytes.size(), digest));
    std::string out;
    for (auto byte : digest) {
        char v[3];
        std::snprintf(v, sizeof v, "%02x", byte);
        out += v;
    }
    return out;
}
bool cut = false;
bool write(const fs::path &p, std::string_view body) {
    auto tmp = p;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::binary);
    out.write(body.data(), body.size());
    out.close();
    if (!out || cut)
        return false;
    fs::rename(tmp, p);
    return true;
}
} // namespace

int main() {
    auto dir = fs::temp_directory_path() /
               ("party-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(dir));
    Store db{dir, "day", hash, write};
    auto packs = example::packs();
    Party game, loaded;
    game.install(packs);
    loaded.install(packs);
    const std::string disc(64, 'a');
    const uint8_t a[] = {1, 2, 3}, b[] = {1, 2, 4};
    auto original = db.freeze(game, 1);
    CHECK(game.join("guild.scout"));
    CHECK(original->prepare(disc, a));
    auto changed = db.freeze(game, 1);
    CHECK(!changed->prepare(disc, a)); // conflicting bytes cannot displace a prior pair
    cut = true;
    CHECK(!changed->prepare(disc, b));
    CHECK(!db.load(loaded, disc, 1, b));
    CHECK(db.load(loaded, disc, 1, a) && !loaded.active("guild.scout"));
    cut = false;
    CHECK(changed->prepare(disc, b) && changed->prepare(disc, b));
    // If the card commit fails, the same old log still selects its original state.
    CHECK(db.load(loaded, disc, 1, a) && !loaded.active("guild.scout"));
    CHECK(!db.load(loaded, disc, 2, b));
    CHECK(!db.load(loaded, std::string(64, 'b'), 1, b));
    loaded.install({});
    CHECK(db.load(loaded, disc, 1, b) && !loaded.active("guild.scout"));
    loaded.install(packs);
    CHECK(loaded.active("guild.scout"));
    auto path = dir / Binding{disc, "day", 1, hash(b)}.name();
    std::fstream corrupt(path, std::ios::in | std::ios::out | std::ios::binary);
    corrupt.put('!');
    corrupt.close();
    CHECK(!db.load(loaded, disc, 1, b) && loaded.active("guild.scout"));
    CHECK(db.load(loaded, disc, 1, a) && !loaded.active("guild.scout"));
    db.profile = "../day";
    CHECK(!db.load(loaded, disc, 1, b));
    fs::remove_all(dir);
}
