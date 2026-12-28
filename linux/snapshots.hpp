#pragma once
#include "journal.hpp"
#include <iostream>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

// A build number invalidates native code, never player progress. Run under
// the profile lock, after resolving the disc, font and resource overrides.
namespace snapshots {
namespace fs = std::filesystem;
using Path = fs::path;

inline bool quick(const Path &p) {
    const auto name = p.filename().u8string();
    return name.size() > 12 && name.starts_with(u8"quick_") && name.ends_with(u8".state");
}
inline bool newer(const Path &a, const Path &b) {
    if (b.empty()) return true;
    const auto t = fs::last_write_time(a), u = fs::last_write_time(b);
    if (t != u) return t > u;
    if (a.filename() != b.filename()) return a.filename() > b.filename();
    return a > b;
}

inline Path sidecar(Path p) {
    p += ".ps2";
    return p;
}

// A partial copy is never visible as a slot. Publish the optional comparison
// card first. Neither this operation nor a later load restores it as card.ps2.
inline void importFile(const Path &source, const Path &dest) {
    Path temp = dest;
    temp += ".importing";
    if (journey::occupied(dest) || fs::is_symlink(temp))
        throw std::runtime_error("Snapshot destination is occupied");
    if (fs::is_regular_file(temp)) fs::remove(temp);
    try {
        const auto stamp = fs::last_write_time(source);
        const auto size = fs::file_size(source);
        fs::copy_file(source, temp);
        if (fs::file_size(temp) != size || fs::file_size(source) != size ||
            fs::last_write_time(source) != stamp ||
            (dest.extension() != ".ps2" && !journey::readable(temp, dest.extension() == ".slot")))
            throw std::runtime_error("Save changed during import. Retry with the original file.");
        fs::last_write_time(temp, stamp);
#ifndef _WIN32
        int fd = ::open(temp.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) throw std::runtime_error("Cannot confirm the imported save.");
        int result = ::fsync(fd);
        if (::close(fd) || result) throw std::runtime_error("Cannot finish save import. Check free space.");
#endif
        fs::rename(temp, dest);
    } catch (...) {
        std::error_code ec;
        if (fs::is_regular_file(fs::symlink_status(temp, ec))) fs::remove(temp, ec);
        throw;
    }
}

struct Library {
    Path dir, newest;
    std::string warning;
    bool preventResume = false;

    void check() {
        newest.clear();
        for (const auto &p : fs::directory_iterator(dir)) {
            if (!quick(p.path())) continue;
            if (!fs::is_regular_file(p.symlink_status())) {
                warning = "unreadable";
                continue;
            }
            if (newer(p.path(), newest)) newest = p.path();
        }
        if (!newest.empty() && !journey::readable(newest, false)) {
            warning = "unreadable";
            preventResume = true;
        }
    }

    // Only the latest F5 save is accessible from F8 or --resume. Leave the
    // entire original history, its input recordings and card copies in place.
    // For numbered records merge by slot, not by the last build launched.
    void migrate(const Path &cache, const Path &suffix) {
        std::array<Path, journey::slots> slots{};
        Path last;
        bool clash = false;
        const auto base = fs::weakly_canonical(cache);
        if (!fs::is_directory(cache)) return;
        for (const auto &build : fs::directory_iterator(cache)) {
            const auto name = build.path().filename().u8string();
            if (name.empty() || name.size() > 9 || name.find_first_not_of(u8"0123456789") != name.npos) continue;
            const auto from = (build.path() / suffix / "states").lexically_normal();
            if (!fs::is_directory(from)) continue;
            if (fs::weakly_canonical(from) != base / from.lexically_relative(cache)) {
                warning = "unreadable";
                continue;
            }
            for (const auto &p : fs::directory_iterator(from)) {
                const auto &file = p.path();
                const bool fast = quick(file);
                if (!fast && file.extension() != ".slot") continue;
                if (!fs::is_regular_file(p.symlink_status())) {
                    warning = "unreadable";
                    continue;
                }
                if (fast) {
                    if (newer(file, last)) last = file;
                    continue;
                }
                for (int i = 0; i < journey::slots; ++i) {
                    if (file != journey::path(from, i)) continue;
                    if (!slots[i].empty()) clash = true;
                    if (newer(file, slots[i])) slots[i] = file;
                    break;
                }
            }
        }
        if (!last.empty() && (newest.empty() || fs::last_write_time(last) > fs::last_write_time(newest))) {
            auto dest = dir / last.filename();
            if (!journey::readable(last, false)) {
                warning = "unreadable";
                preventResume = true;
            } else {
                for (int i = 1; journey::occupied(dest) || journey::occupied(sidecar(dest)); ++i)
                    dest = dir / ("quick_import_" + std::to_string(i) + ".state");
                const auto card = sidecar(last);
                const bool paired = fs::is_regular_file(fs::symlink_status(card)) && fs::file_size(card) == 0x840000;
                if (paired)
                    importFile(card, sidecar(dest));
                try {
                    importFile(last, dest);
                } catch (...) {
                    std::error_code ec;
                    if (paired) fs::remove(sidecar(dest), ec);
                    throw;
                }
                newest = dest;
                std::cerr << "[saves] Imported latest F5 record from " << last << '\n';
            }
        }
        bool imported = false;
        for (int i = 0; i < journey::slots; ++i) {
            if (slots[i].empty()) continue;
            const auto dest = journey::path(dir, i);
            if (journey::occupied(dest)) {
                if (!fs::is_regular_file(fs::symlink_status(dest)) ||
                    fs::last_write_time(slots[i]) > fs::last_write_time(dest))
                    warning = "unreadable"; // Never overwrite a newer-format library on rollback.
                continue;
            }
            if (!journey::readable(slots[i], true)) {
                warning = "unreadable";
                continue;
            }
            importFile(slots[i], dest);
            imported = true;
            std::cerr << "[saves] Imported slot " << i + 1 << " from " << slots[i] << '\n';
        }
        if (clash && imported && warning.empty()) warning = "conflict";
    }
};

inline Path location(const Path &data, const std::string &language, const Path &profile, const std::string &build) {
    const auto cache = data / "cache" / language;
    const auto suffix = profile.lexically_relative(cache / build);
    const auto dir = (data / "snapshots" / language / suffix / "states").lexically_normal();
    if (suffix.empty() || *suffix.begin() == ".." || fs::weakly_canonical(dir) != fs::canonical(data) / dir.lexically_relative(data)
        || fs::weakly_canonical(cache) != fs::canonical(data) / "cache" / language)
        throw std::runtime_error("Refusing a linked snapshot directory.");
    return dir;
}

inline Library open(const Path &data, const std::string &language, const Path &profile, const std::string &build) {
    const auto cache = data / "cache" / language;
    const auto suffix = profile.lexically_relative(cache / build);
    const auto dir = location(data, language, profile, build);
    fs::create_directories(dir);
    Library lib{dir, {}, {}};
    lib.check();
    try {
        lib.migrate(cache, suffix);
    } catch (const std::exception &error) {
        std::cerr << "[saves] Could not import earlier saves: " << error.what() << '\n';
        lib.warning = "storage";
        lib.preventResume = true;
    }
    return lib;
}
} // namespace snapshots
