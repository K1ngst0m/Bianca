// c++ -std=c++20 -Ipc tools/test_snapshots.cpp -o test_snapshots
// Synthetic envelopes. No game, card image or GPU is required.
#include "../linux/snapshots.hpp"
#include <cassert>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

static void record(const fs::path &p, unsigned version = 12) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary);
    f.write("PS2STATE", 8).write(reinterpret_cast<char *>(&version), 4).write("ee\0\0\0\0\0", 8);
    f.seekp((32u << 20) + 20).write("end\0\0\0\0", 8);
    if (p.extension() == ".slot") {
        journey::Footer footer{};
        footer.time = 1;
        footer.bytes = f.tellp();
        footer.signature = journey::format;
        f.seekp(footer.bytes + journey::tailSize - sizeof footer);
        f.write(reinterpret_cast<const char *>(&footer), sizeof footer);
    }
    assert(f.good());
}

int main() {
    auto root = fs::temp_directory_path() /
        ("save-check-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(root));
    // The menu verifies the machine and reads its preview on one open file.
    auto slot = journey::path(root, 0);
    journey::Entry preview;
    record(slot, 4);
    assert(preview.read(slot, true, true) && preview.data.time && preview.photo.pixels.empty());
    record(slot, 14);
    assert(preview.read(slot) && !preview.read(slot, true, true) && !preview.data.time);
    record(slot, 13);
    const auto link = journey::path(root, 1);
    fs::create_symlink(slot, link);
    assert(!preview.read(link, true, true) && !journey::readable(link, true));
    fs::remove(link);
    std::uint64_t zero = 0;
    std::fstream(slot, std::ios::in | std::ios::out | std::ios::binary)
        .seekp(-std::streamoff(sizeof(journey::Footer)), std::ios::end)
        .write(reinterpret_cast<const char *>(&zero), sizeof zero);
    assert(preview.read(slot) && !preview.read(slot, true, true) && !journey::readable(slot, true));
    fs::remove(slot);
    auto old = root / "cache/en/44/states", later = root / "cache/en/45/states";
    auto reopen = [&](std::string version = "46", std::string lang = "en", std::string suffix = "") {
        fs::path profile = root / "cache" / lang / version;
        if (!suffix.empty()) profile /= suffix;
        return snapshots::open(root, lang, profile, version);
    };
    auto before = old / "quick_old.state", after = later / "quick_new.state";
    record(after, 13);
    record(before);
    auto time = fs::last_write_time(after);
    fs::last_write_time(before, time - 1h);
    std::ofstream(snapshots::sidecar(after)).put('x');
    fs::resize_file(snapshots::sidecar(after), 0x840000);
    record(journey::path(old, 0));
    record(journey::path(later, 0), 13);
    fs::last_write_time(journey::path(old, 0), time - 1h);
    fs::last_write_time(journey::path(later, 0), time);
    for (int n = 1; n < 8; ++n) record(journey::path(n % 2 ? old : later, n));
    auto lib = reopen();
    assert(lib.warning == "conflict" && !lib.preventResume);
    assert(lib.newest.filename() == after.filename());
    assert(fs::last_write_time(lib.newest) == time);
    assert(fs::file_size(snapshots::sidecar(lib.newest)) == 0x840000);
    assert(fs::exists(before) && fs::exists(after) && !fs::exists(root / "saves"));
    for (int n = 0; n < 8; ++n) {
        journey::Entry e;
        auto p = journey::path(lib.dir, n);
        assert(journey::readable(p, true) && e.read(p, true, true) && e.photo.pixels.empty());
    }
    assert(fs::last_write_time(journey::path(lib.dir, 0)) == time);
    assert(reopen().warning.empty());
    assert(reopen("47").newest == lib.newest);
    for (auto name : {"kana", "mods/abc", "packs/demo/abc"})
        assert(reopen("46", "en", name).newest.empty());
    for (auto lang : {"zh", "ja", "ar"}) assert(reopen("46", lang).newest.empty());
    record(later.parent_path() / "mods/abc/states/quick_mod.state");
    assert(reopen("46", "en", "mods/abc").newest.filename() == "quick_mod.state");
    auto bad = later / "quick_unknown.state";
    record(bad, 14);
    fs::last_write_time(bad, time + 2h);
    auto fault = reopen();
    assert(fault.preventResume && fault.warning == "unreadable" && fs::exists(bad));
    assert(!fs::exists(lib.dir / bad.filename()));
    fs::remove(bad);
    // Fail after publishing the comparison card, then retry. A failed
    // import must never leave a pair that could pass the card guard.
    const auto blocked = lib.dir / "quick_newer.state.importing";
    const auto newer = later / "quick_newer.state";
    record(newer);
    fs::last_write_time(newer, time + 1h);
    std::ofstream(snapshots::sidecar(newer)).put('y');
    fs::resize_file(snapshots::sidecar(newer), 0x840000);
    fs::create_directory(blocked);
    auto full = reopen();
    assert(full.warning == "storage" && full.preventResume);
    assert(!fs::exists(snapshots::sidecar(lib.dir / newer.filename())));
    assert(fs::exists(newer) && fs::exists(snapshots::sidecar(newer)));
    fs::remove(blocked);
    auto retried = reopen();
    assert(retried.warning.empty() && retried.newest.filename() == newer.filename());
    assert(std::ifstream(snapshots::sidecar(retried.newest)).get() == 'y');
    fs::remove(journey::path(later, 0));
    fs::create_symlink(before, journey::path(later, 0));
    assert(reopen().warning == "unreadable" && fs::exists(before));
    fs::resize_file(journey::path(lib.dir, 6), 15);
    assert(!journey::readable(journey::path(lib.dir, 6), true));
    assert(journey::oldest(lib.dir, [](const auto &p) { return journey::readable(p, true); }) != 6);
    fs::remove_all(root / "cache");
    assert(reopen("50").newest == retried.newest);
    assert(fs::file_size(journey::path(lib.dir, 6)) == 15);
    fs::remove_all(root);
}
