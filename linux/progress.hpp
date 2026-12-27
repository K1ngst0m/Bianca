#pragma once
#include <map>

// A local, versioned transfer of one profile. Disc images, native binaries,
// settings, input traces and installation-specific paths never travel with it.
namespace progress {
using Index = map<string, string>;
inline constexpr auto quick = "quick_transfer.state";
inline constexpr auto paired = "quick_transfer.state.ps2";

inline bool hexDigest(const string &id) {
    return id.size() == 64 && id.find_first_not_of("0123456789abcdef") == string::npos;
}
inline bool hint(const string &name) {
    return name.starts_with("ds-") && name.size() > 3 && name.size() <= 23 &&
           name.find_first_not_of("0123456789", 3) == string::npos;
}
inline bool slot(const string &name) {
    for (int i = 0; i < journey::slots; ++i)
        if (name == journey::path({}, i).string()) return true;
    return false;
}
inline bool valid(const Path &file, const string &name) {
    if (fs::is_symlink(file) || !fs::is_regular_file(file)) return false;
    if (name == "card.ps2" || name == paired) return card_health::valid(file);
    if (name == quick || slot(name)) return journey::readable(file, name != quick);
    if (hint(name) && fs::file_size(file) <= 4) {
        auto text = readText(file);
        return text == "DS\n" || text == "DS\r\n";
    }
    return false;
}

struct Profile {
    Path save, states;
    string identity;
    bool expansion;
    Path destination(const string &name) const {
        if (name == "card.ps2") return save / name;
        if (hint(name)) return save / "expanded-logs" / name.substr(3);
        if (name == quick || name == paired || slot(name)) return states / name;
        throw runtime_error("Unknown progress record.");
    }
    Index read(const Path &folder, bool requireExpansion) const {
        noLink(folder);
        auto manifest = folder / "progress.txt", seal = folder / "progress.sha256";
        noLink(manifest);
        noLink(seal);
        if (!fs::is_regular_file(manifest) || !fs::is_regular_file(seal) ||
            fs::file_size(manifest) > 65536 || fs::file_size(seal) != 65 ||
            readText(seal) != hashFile(manifest) + "\n")
            throw runtime_error("Incomplete progress folder. Copy the entire folder again.");
        istringstream in(readText(manifest));
        string header, id, ds, name, digest;
        if (!getline(in, header) || header != "Bianca progress 1" || !getline(in, id) || id != identity ||
            !getline(in, ds) || (ds != "DS" && ds != "base"))
            throw runtime_error("Select the same disc language, font and resource profile as on the source device.");
        if (requireExpansion && ds == "DS" && !expansion)
            throw runtime_error("Install DS content before importing this profile. No saves changed.");
        Index index;
        while (in >> name) {
            destination(name); // Accept only fixed names and bounded decimal IDs.
            if (!(in >> digest) || !hexDigest(digest) || !index.emplace(name, digest).second)
                throw runtime_error("Invalid progress index.");
        }
        if ((!index.contains(quick) && index.contains(paired)) ||
            none_of(index.begin(), index.end(), [](const auto &p) { return !hint(p.first); }))
            throw runtime_error("No usable progress found.");
        return index;
    }
    void requireEmpty(const snapshots::Library &lib) const {
        for (auto name : {"card.ps2", "backups", "card.backups", "before-delete", "expanded-logs", "recovery"})
            if (journey::occupied(save / name))
                throw runtime_error("Destination has card data. Choose a fresh profile. Nothing was replaced.");
        if (!lib.warning.empty() || !lib.newest.empty())
            throw runtime_error("Destination has quick saves. Nothing was replaced.");
        for (const auto &file : fs::directory_iterator(states))
            if (file.path().extension() == ".slot" || file.path().extension() == ".state")
                throw runtime_error("Destination has saved records. Nothing was replaced.");
    }
    void pack(const Path &out, const snapshots::Library &lib) const {
        if (!lib.warning.empty()) throw runtime_error("Resolve the save warning before exporting.");
        map<string, Path> files;
        auto add = [&](const string &name, const Path &file) {
            if (!journey::occupied(file)) return;
            if (!valid(file, name)) throw runtime_error("Unreadable progress record: " + name);
            files.emplace(name, file);
        };
        add("card.ps2", save / "card.ps2");
        if (!lib.newest.empty()) {
            add(quick, lib.newest);
            add(paired, snapshots::sidecar(lib.newest));
        }
        for (int i = 0; i < journey::slots; ++i) {
            auto file = journey::path(states, i);
            add(file.filename().string(), file);
        }
        if (files.empty()) throw runtime_error("No progress to export.");
        auto hints = save / "expanded-logs";
        noLink(hints);
        if (fs::is_directory(hints))
            for (const auto &f : fs::directory_iterator(hints))
                add("ds-" + f.path().filename().string(), f.path());
        if (journey::occupied(out)) throw runtime_error("Choose a new folder for the export.");
        auto tmp = out;
        tmp += ".partial";
        if (!fs::create_directory(tmp)) throw runtime_error("Choose an unused export name.");
        try {
            string body = "Bianca progress 1\n" + identity + (expansion ? "\nDS\n" : "\nbase\n");
            for (const auto &[name, file] : files) {
                auto digest = hashFile(file);
                cards::install(file, tmp / name, digest);
                body += name + " " + digest + "\n";
            }
            if (body.size() > 65536) throw runtime_error("Too many progress entries.");
            writeText(tmp / "progress.txt", body);
            writeText(tmp / "progress.sha256", hashFile(tmp / "progress.txt") + "\n");
            read(tmp, false);
#ifndef _WIN32
            cards::syncPath(tmp / "progress.txt");
            cards::syncPath(tmp / "progress.sha256");
            cards::syncPath(tmp);
#endif
            fs::rename(tmp, out);
#ifndef _WIN32
            cards::syncPath(out.parent_path());
#endif
        } catch (...) {
            error_code ec;
            fs::remove_all(tmp, ec);
            throw;
        }
        cout << "Exported " << files.size() << " verified records to " << out << endl;
    }

    // Publish the complete local staging directory only after verifying all
    // files. A crash after publication needs neither the other PC nor its USB
    // drive. Finish by moving the remaining files at the next locked startup.
    Path pending() const { return save / ".incoming-progress"; }
    void finish() const {
        if (!journey::occupied(pending())) return;
        const auto items = read(pending(), false);
        noLink(save / "expanded-logs");
        for (const auto &[name, digest] : items) {
            auto file = pending() / name, target = destination(name);
            if (!journey::occupied(file)) file = target;
            else if (journey::occupied(target))
                throw runtime_error("A save appeared during transfer. Resolve the conflict before continuing.");
            if (!valid(file, name) || hashFile(file) != digest)
                throw runtime_error("Interrupted transfer failed verification. Keep the original export.");
        }
        for (const auto &[name, digest] : items) {
            auto file = pending() / name, target = destination(name);
            if (!journey::occupied(file)) continue;
            fs::create_directories(target.parent_path());
            fs::rename(file, target);
#ifndef _WIN32
            cards::syncPath(target.parent_path());
#endif
        }
        auto done = save / ".transfer-receipt";
        if (journey::occupied(done)) throw runtime_error("Transfer receipt already exists.");
        fs::rename(pending(), done);
#ifndef _WIN32
        cards::syncPath(save);
#endif
        fs::remove(done / "progress.txt");
        fs::remove(done / "progress.sha256");
        fs::remove(done);
        cout << "Restored " << items.size() << " verified records." << endl;
    }

    void unpack(const Path &source, const snapshots::Library &lib) const {
        requireEmpty(lib);
        const auto index = read(source, true);
        auto stage = save / ".transfer-stage";
        if (journey::occupied(save / ".transfer-receipt"))
            throw runtime_error("Check the previous transfer receipt before retrying.");
        // Loss of power before publication leaves only scratch copies.
        // Never delete an unexpected entry or follow a link on retry.
        noLink(stage);
        if (!fs::create_directory(stage)) {
            for (const auto &item : fs::directory_iterator(stage)) {
                auto name = item.path().filename().string();
                if (item.is_symlink() || !item.is_regular_file() || fs::hard_link_count(item.path()) != 1 ||
                    (!index.contains(name) && name != ".bianca-card.part" &&
                     name != "progress.txt" && name != "progress.sha256"))
                    throw runtime_error("Unrecognized files in the transfer staging folder.");
            }
        }
        try {
            for (const auto &[name, digest] : index) {
                if (!valid(source / name, name)) throw runtime_error("Missing or damaged record: " + name);
                cards::install(source / name, stage / name, digest);
            }
            for (auto name : {"progress.txt", "progress.sha256"})
                cards::install(source / name, stage / name, hashFile(source / name));
            if (read(stage, true) != index) throw runtime_error("Transfer source changed.");
            fs::rename(stage, pending());
#ifndef _WIN32
            cards::syncPath(save);
#endif
        } catch (...) {
            error_code ec;
            fs::remove_all(stage, ec);
            throw;
        }
        finish();
    }
};
}
