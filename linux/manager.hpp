#pragma once
#include "desk.hpp"
#ifdef _WIN32
#include "../models/pack.hpp"
#else
#include "native/runtime/src/gs/models/pack.hpp"
#endif
#include <ctime>

// Management runs between child processes under the parent session lock.
// A restore never replaces a live profile. Publish the pointer last.
namespace manager {
inline bool slug(const string &s) {
    return !s.empty() && s.size() <= 32 &&
           s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == string::npos;
}
inline string choice(const Path &path) {
    noLink(path);
    string s;
    if (fs::is_regular_file(path) && fs::file_size(path) <= 64)
        ifstream(path) >> s;
    return slug(s) ? s : "";
}
inline string stamp() {
    auto t = time(nullptr);
    char buf[32]{};
    strftime(buf, sizeof buf, "%Y-%m-%d-%H%M%S", gmtime(&t));
    return buf;
}
inline vector<Path> folders(const Path &base) {
    vector<Path> out;
    if (!fs::is_symlink(base) && fs::is_directory(base))
        for (auto &f : fs::directory_iterator(base))
            if (!f.is_symlink() && f.is_directory())
                out.push_back(f.path());
    sort(out.rbegin(), out.rend());
    return out;
}
inline Path preview(const Path &base) {
    journey::Entry e;
    Path result;
    uint64_t newest = 0;
    for (int i = 0; i < journey::slots; ++i) {
        auto file = journey::path(base, i);
        if (e.read(file, false) && e.data.time > newest) {
            newest = e.data.time;
            result = file;
        }
    }
    return result;
}
struct Action {
    unsigned kind;
    Path file;
    string value;
};
struct Menu {
    Path data, base, cacheProfile, save, profile, config;
    string lang, build, id, active;
    unsigned options = 0;
    map<unsigned, Action> actions;
    string catalog;
    Menu(Path root, Path original, Path cache, string language, string version, string hash, Path settings)
        : data(root), base(original), cacheProfile(cache), save(original), profile(cache), config(settings),
          lang(language), build(version) {
        noLink(base);
        auto where = snapshots::location(data, lang, profile, build);
        id = hash + "/" + where.lexically_relative(data / "snapshots").generic_string();
        auto flags = choice(config / "reading");
        if (flags.size() == 1 && flags[0] >= '0' && flags[0] <= '7')
            options = flags[0] - '0';
        active = choice(base / "active-copy");
        if (active == "main")
            active.clear();
        noLink(base / "copies");
        if (!active.empty()) {
            save = base / "copies" / active;
            profile = cacheProfile / "copies" / active;
            noLink(save);
            if (choice(save / "complete") != "yes")
                throw runtime_error("Missing progress copy. Check your saves folder.");
        }
    }
    void add(unsigned kind, const string &title, const string &detail, const Path &file = {}, string value = {},
             Path thumb = {}) {
        unsigned code = 100 + actions.size();
        if (code > 240)
            return;
        actions[code] = {kind, file, value};
        string key = "BIANCA_PREVIEW_" + to_string(code);
        if (!thumb.empty() && fs::weakly_canonical(thumb) == thumb)
            put(key.c_str(), thumb);
        else
            unsetenv(key.c_str());
        catalog += to_string(kind) + " " + to_string(code) + " " + title + "|" + detail + "\n";
    }
    Path job() const { return data / "cache" / "menu-request"; }
    void list(bool mods, const string &model, bool models, const string &resource, bool ds) {
        noLink(job());
        auto tmp = job();
        tmp += ".tmp";
        noLink(tmp);
        fs::remove(job());
        put("BIANCA_JOB", job());
        put("BIANCA_READING", to_string(options));
        put("BIANCA_ACTIVE", lang + " / " + (active.empty() ? "main" : active) + (ds ? " / DS" : "") +
                                 (resource.empty() ? "" : " / Mod"));
        for (unsigned k = desk::large; k <= desk::steady; ++k)
            add(k, "", "");
        if (models)
            add(desk::model, model.empty() ? "* PS2" : "PS2", "");
        if (mods)
            add(desk::resource, resource.empty() ? "* PS2" : "PS2", "");
        auto dir = data / "mods" / "models";
        if (models && fs::is_directory(dir) && fs::weakly_canonical(dir) == dir)
            for (auto &f : fs::directory_iterator(dir)) {
                if (f.is_symlink() || !f.is_regular_file() || f.path().extension() != ".bmodel")
                    continue;
                auto s = f.path().stem().string();
                if (!slug(s))
                    continue;
                char magic[8]{};
                ifstream(f.path(), ios::binary).read(magic, 8);
                string ver = string(magic, 8) == "BIAMOD01"   ? "v1"
                             : string(magic, 8) == "BIAMOD02" ? "v2"
                                                              : "?";
                add(desk::model, (s == model ? "* " : "") + s, ver, f.path(), s);
            }
        if (mods && fs::weakly_canonical(data / "mods" / lang) == data / "mods" / lang) {
            auto root = data / "mods" / lang;
            if (fs::is_directory(root / "DATA"))
                add(desk::resource, (resource == "default" ? "* default" : "default"), lang, root, "default");
            for (auto &d : folders(root / "packs")) {
                auto s = d.filename().string();
                if (slug(s) && s != "default")
                    add(desk::resource, (resource == s ? "* " : "") + s, lang, d, s);
            }
        }
        add(desk::profile, active.empty() ? "* main" : "main", lang, base, "main",
            preview(snapshots::location(data, lang, cacheProfile, build)));
        for (auto &d : folders(base / "copies")) {
            auto s = d.filename().string();
            if (slug(s) && choice(d / "complete") == "yes")
                add(desk::profile, (active == s ? "* " : "") + s, lang, d, s,
                    preview(snapshots::location(data, lang, cacheProfile / "copies" / s, build)));
        }
        for (unsigned k : {desk::restore, desk::receive}) {
            auto root = k == desk::restore ? base / "history" : data / "Transfers";
            for (auto &d : folders(root)) {
                auto meta = d / "progress.txt";
                if (fs::is_symlink(meta) || !fs::is_regular_file(meta) || fs::file_size(meta) > 65536)
                    continue;
                ifstream in(meta);
                string header, identity, needs;
                getline(in, header);
                getline(in, identity);
                getline(in, needs);
                auto title = d.filename().u8string();
                string name(title.begin(), title.end());
                if (header != "Bianca progress 1" || name.size() > 64 ||
                    name.find_first_not_of(
                        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_. ") != string::npos)
                    continue;
                string required = (needs == "DS" || needs == "base") ? needs : "?";
                add(k, name, identity == id ? lang + " / " + required : "!", d, "", preview(d));
            }
        }
        put("BIANCA_DESK", catalog);
    }
    static bool modelValid(const Path &file) {
        ps2::gs::model::Mesh test;
        vector<uint32_t> tables;
        ps2::gs::model::load(file, tables, test);
        return !test.points.empty();
    }
    void apply(bool ds) {
        noLink(job());
        string s = choice(job());
        fs::remove(job());
        auto code = stoul(s);
        if (code == 91 || code == 92) {
            auto root = code == 91 ? base / "history" : data / "Transfers";
            noLink(root);
            fs::create_directories(root);
            auto lib = snapshots::open(data, lang, profile, build);
            progress::Profile{save, lib.dir, id, ds}.pack(root / (lang + "-" + stamp()), lib);
            return;
        }
        auto a = actions.at(code);
        if (a.kind == desk::model && !a.value.empty() && !modelValid(a.file))
            throw runtime_error("Invalid model mod.");
        if (a.kind == desk::restore || a.kind == desk::receive) {
            noLink(a.file.parent_path());
            noLink(a.file);
            auto origin = snapshots::open(data, lang, profile, build);
            if (fs::exists(save / "card.ps2") || !origin.newest.empty() || !preview(origin.dir).empty()) {
                auto history = base / "history";
                noLink(history);
                fs::create_directories(history);
                progress::Profile{save, origin.dir, id, ds}.pack(history / (lang + "-auto-" + stamp()), origin);
            }
            string key = stamp();
            Path dest = base / "copies" / key;
            noLink(base / "copies");
            fs::create_directories(base / "copies");
            if (!fs::create_directory(dest))
                throw runtime_error("Copy exists");
            auto lib = snapshots::open(data, lang, cacheProfile / "copies" / key, build);
            progress::Profile{dest, lib.dir, id, ds}.unpack(a.file, lib);
            commitText(dest / "complete", "yes");
            commitText(base / "active-copy", key);
        } else if (a.kind == desk::profile)
            commitText(base / "active-copy", a.value);
        else if (a.kind >= desk::large)
            commitText(config / "reading", to_string(options ^ (1u << (a.kind - desk::large))));
        else
            commitText(config / (a.kind == desk::model ? "model" : "resource"), a.value);
    }
};
} // namespace manager
