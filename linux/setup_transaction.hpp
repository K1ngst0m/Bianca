#pragma once
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

// Under the exclusive library lock. Only generated players, verified discs
// and their receipts can be replaced. Never move player saves into this log.
class SetupTransaction {
    using Path = std::filesystem::path;
    Path game, pending;
    bool active = true;

    static bool allowed(const Path &p) {
        auto dir = p.parent_path().u8string();
        if (!dir.empty() && dir != u8"ja" && dir != u8"zh" && dir != u8"en" && dir != u8"ar" && dir != u8"es" && dir != u8"it" && dir != u8"ko") return false;
        auto name = p.filename().u8string();
        if (name == u8"play" || name == u8"play.exe" || name == u8"disc.iso") return true;
        if (dir.empty() && (name == u8"primary" || name == u8"language")) return true;
        const auto i = name.starts_with(u8"ready-") ? 6u :
                       dir.empty() && name.starts_with(u8"library-") ? 8u : 0u;
        return i && name.size() > i && name.find_first_not_of(u8"0123456789", i) == name.npos;
    }

    // The marker is removed last, so a cleanup interrupted by a second
    // process exit remains recognizable. Do not clear unrelated directories.
    static bool owned(const Path &dir) {
        namespace fs = std::filesystem;
        if (!fs::exists(dir)) return false;
        if (fs::is_directory(dir) && fs::is_empty(dir)) {
            fs::remove(dir);
            return false;
        }
        if (!fs::is_directory(fs::symlink_status(dir / ".bianca-v1")))
            throw std::runtime_error("Unexpected setup folder. Keep it and check the game directory.");
        return true;
    }
    static void clean(const Path &dir) {
        namespace fs = std::filesystem;
        if (!owned(dir)) return;
        for (const auto &key : {"base", "ja", "zh", "en", "ar", "es", "it", "ko"}) {
            auto folder = dir / key;
            if (fs::is_symlink(folder)) throw std::runtime_error("Linked setup folder.");
            if (!fs::exists(folder)) continue;
            std::vector<Path> files;
            for (const auto &entry : fs::directory_iterator(folder)) {
                auto name = entry.path().filename();
                if (!allowed(std::string(key) == "base" ? name : Path(key) / name))
                    throw std::runtime_error("Unexpected file in setup recovery.");
                files.push_back(entry.path());
            }
            for (const auto &file : files) fs::remove(file);
            fs::remove(folder);
        }
        fs::remove(dir / ".bianca-v1");
        fs::remove(dir);
    }
    static void finish(const Path &pending) {
        // A kill during cleanup must never roll back half a successful build.
        auto done = pending;
        done += ".done";
        std::filesystem::rename(pending, done);
        try { clean(done); } catch (...) { /* Committed. Retry cleanup at next launch. */ }
    }

public:
    static void recover(const Path &game) {
        namespace fs = std::filesystem;
        const auto pending = game / ".setup-undo";
        auto done = pending;
        done += ".done";
        if (fs::is_symlink(done) || fs::is_symlink(pending))
            throw std::runtime_error("Linked setup log. Check your game folder.");
        clean(done);
        if (!owned(pending)) return;
        // Keep directory markers for absent files until the whole rollback
        // succeeds. An already restored original has no remaining log entry.
        for (const auto &key : {"base", "ja", "zh", "en", "ar", "es", "it", "ko"}) {
            const auto folder = pending / key;
            const auto dest = std::string(key) == "base" ? game : game / key;
            if (fs::is_symlink(folder) || fs::is_symlink(dest))
                throw std::runtime_error("Linked setup folder. Check your game folder.");
            if (!fs::exists(folder)) continue;
            std::vector<Path> entries;
            for (auto &e : fs::directory_iterator(folder)) entries.push_back(e.path());
            for (auto &old : entries) {
                const auto file = dest / old.filename();
                if (!allowed(file.lexically_relative(game)) || fs::is_symlink(old) ||
                    fs::is_symlink(file) || (fs::exists(file) && !fs::is_regular_file(file)))
                    throw std::runtime_error("Unexpected file in setup recovery. Check your game folder.");
                if (fs::is_directory(old) && fs::is_empty(old)) fs::remove(file);
                else if (fs::is_regular_file(old)) fs::rename(old, file);
                else throw std::runtime_error("Damaged setup recovery log.");
            }
        }
        finish(pending);
    }

    explicit SetupTransaction(const Path &dir) : game(dir), pending(dir / ".setup-undo") {
        if (!std::filesystem::create_directory(pending))
            throw std::runtime_error("Unfinished setup. Restart to restore the previous build.");
        std::filesystem::create_directory(pending / ".bianca-v1");
    }
    SetupTransaction(const SetupTransaction &) = delete;
    void protect(const Path &file) {
        namespace fs = std::filesystem;
        auto rel = file.lexically_relative(game);
        if (!allowed(rel) || fs::is_symlink(file.parent_path()) || fs::is_symlink(file))
            throw std::runtime_error("Unexpected setup target.");
        auto folder = pending / (rel.has_parent_path() ? rel.parent_path() : Path("base"));
        fs::create_directory(folder);
        auto old = folder / file.filename();
        if (fs::exists(old)) return;
        if (!fs::exists(file)) fs::create_directory(old);
        else if (fs::is_regular_file(file)) fs::rename(file, old);
        else throw std::runtime_error("Expected a regular file during setup.");
    }
    void commit() {
        finish(pending);
        active = false;
    }
    ~SetupTransaction() {
        if (active) {
            try { recover(game); }
            catch (...) { /* Keep the undo log. Next launch retries before opening the library. */ }
        }
    }
};
