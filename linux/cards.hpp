#pragma once
// Called under both the library and profile card locks.
namespace cards {
#ifndef _WIN32
inline void syncPath(const Path &p) {
    int fd = open(p.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) throw runtime_error("Cannot open the card copy for synchronization.");
    int result = fsync(fd);
    if (close(fd) || result) throw runtime_error("Cannot confirm the card write. Check disk space and list backups.");
}
#endif

inline void install(const Path &source, const Path &dest, const string &digest) {
    auto dir = dest.parent_path(), tmp = dir / ".bianca-card.part";
    noLink(dir);
    noLink(dest);
    noLink(tmp);
    fs::create_directories(dir);
    if (fs::exists(tmp)) {
        if (!fs::is_regular_file(tmp) || fs::hard_link_count(tmp) != 1)
            throw runtime_error("Unexpected card staging file.");
        fs::remove(tmp);
    }
    try {
        fs::copy_file(source, tmp);
        if (hashFile(tmp) != digest || hashFile(source) != digest)
            throw runtime_error("Card copy changed. Destination kept.");
#ifdef _WIN32
        if (!MoveFileExW(tmp.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw runtime_error("Cannot install the card copy. Check permissions and free space.");
#else
        syncPath(tmp);
        fs::rename(tmp, dest);
        syncPath(dir);
        syncPath(dir.parent_path());
#endif
    } catch (...) {
        error_code ec;
        fs::remove(tmp, ec);
        throw;
    }
}

struct Copy {
    time_t modified;
    string digest;
    Path path;
    string date() const {
        ostringstream text;
        if (auto utc = gmtime(&modified)) text << put_time(utc, "%Y-%m-%d %H:%M:%S UTC");
        return text.str();
    }
};

// Also consider the rotating copies made while playing. They predate the
// launcher's digest index and may be more recent than the last launch.
inline vector<Copy> available(const Path &save, bool formattedOnly) {
    vector<Copy> found;
    for (const auto &dir : {save / "backups", save / "card.backups"}) {
        if (fs::is_symlink(dir) || !fs::is_directory(dir)) continue;
        for (const auto &file : fs::directory_iterator(dir)) {
            const Path &p = file.path();
            if (file.is_symlink() || !file.is_regular_file() || p.extension() != ".ps2" ||
                !card_health::valid(p, !formattedOnly)) continue;
            auto digest = hashFile(p);
            if (dir.filename() == "backups" && p.stem() != digest) continue;
#ifdef _WIN32
            struct _stat64 info {};
            if (_wstat64(p.c_str(), &info) == 0)
#else
            struct stat info {};
            if (stat(p.c_str(), &info) == 0)
#endif
                found.push_back({info.st_mtime, digest, p});
        }
    }
    sort(found.begin(), found.end(), [](const Copy &a, const Copy &b) {
        return tie(a.modified, a.digest) > tie(b.modified, b.digest);
    });
    return found;
}

inline void preserve(const Path &card, bool damaged) {
    auto dir = card.parent_path() / (damaged ? "recovery" : "backups");
    noLink(dir);
    auto digest = hashFile(card);
    auto dest = dir / (digest + (damaged ? ".damaged" : ".ps2"));
    noLink(dest);
    if (!fs::exists(dest)) install(card, dest, digest);
    if (!fs::is_regular_file(dest) || fs::hard_link_count(dest) != 1 || hashFile(dest) != digest)
        throw runtime_error("Card backup did not verify. Keep the original and check the backup folder.");
}

// False means the requested maintenance action is finished. Never silently
// boot a blank card over an unreadable one or overwrite a damaged original.
inline bool openProfile(const Path &save, bool listing, string restore) {
    auto card = save / "card.ps2";
    if (listing) {
        cout << "Profile " << save << endl;
        vector<string> seen;
        for (const auto &copy : available(save, false)) {
            if (find(seen.begin(), seen.end(), copy.digest) != seen.end()) continue;
            seen.push_back(copy.digest);
            cout << "verified " << copy.digest << "  " << copy.date() << endl;
        }
        if (seen.empty()) cout << "No verified backups for this card." << endl;
        return false;
    }
    if (!restore.empty() &&
        (restore.size() != 64 || restore.find_first_not_of("0123456789abcdef") != string::npos))
        throw runtime_error("Supply the full verified SHA-256 from --list-backups");
    const bool present = fs::exists(card);
    if (present && (!fs::is_regular_file(card) || fs::hard_link_count(card) != 1))
        throw runtime_error("Expected an independent card.ps2 file. Original kept.");
    bool damaged = present && !card_health::valid(card);
    const bool playing = restore.empty();
    Path from;
    if (!playing || damaged || (!present && (fs::exists(save / "backups") || fs::exists(save / "card.backups")))) {
        auto choices = available(save, playing);
        if (playing) {
            const string reason = damaged ? "The current memory card failed verification." : "The memory card is missing.";
            if (choices.empty()) {
                if (!damaged) return true;
                throw runtime_error(reason + " Original kept. Restore a known good card.ps2 before playing.");
            }
            const auto &latest = choices.front();
            const auto text = reason + "\nRestore all adventure logs from " + latest.date() +
                "?\nLater changes may be missing. The damaged file, if present, will be kept in recovery. "
                "Decline to keep your card unchanged and choose a copy with --list-backups.";
            cerr << text << endl;
            if (!setupui::question(text)) throw runtime_error("Recovery cancelled. No card changed.");
            restore = latest.digest;
        }
        for (const auto &copy : choices)
            if (copy.digest == restore) { from = copy.path; break; }
        if (from.empty()) throw runtime_error("Card backup absent or damaged. Run --list-backups.");
    }
    if (present) preserve(card, damaged);
    if (!from.empty()) {
        install(from, card, restore);
        cout << "Card restored " << restore << endl;
    }
    return playing;
}
}
