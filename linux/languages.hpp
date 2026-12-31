#include "setup_transaction.hpp"
// The first edition stays in game/ so an existing single-disc install upgrades
// in place. Additional editions have their own verified ISO, player and stamp.
const Edition &byLanguage(const string &id) {
    for (const auto &ed : editions)
        if (id == ed.lang) return ed;
    throw runtime_error("Unknown language. Choose ja, zh, en, ar, es, it or ko.");
}

void noLink(const Path &p) {
    if (fs::is_symlink(p)) throw runtime_error("Refusing a linked language file or directory.");
}
void commitText(const Path &file, const string &value) {
    Path tmp = file;
    tmp += ".tmp";
    noLink(file);
    noLink(tmp);
    fs::remove(tmp);
    writeText(tmp, value + "\n");
    fs::rename(tmp, file);
}

struct Library {
    Path game, root, cache;
    string build, primary;
    Path slot(const Edition &ed) const {
        auto dir = ed.lang == primary ? game : game / ed.lang;
        noLink(dir);
        return dir;
    }
    Path stamp(const Path &dir) const { return dir / ("ready-" + build); }
    Path choice() const { return game / "language"; }
    string readChoice() const {
        noLink(choice());
        string value;
        ifstream(choice()) >> value;
        return value.empty() ? primary : value;
    }
    void open() {
        noLink(game);
        SetupTransaction::recover(game);
        noLink(game / "disc.iso");
        noLink(game / "primary");
        ifstream(game / "primary") >> primary;
        if (!primary.empty()) byLanguage(primary);
        else if (fs::is_regular_file(game / "disc.iso")) {
            // v0.0.2 had no language index. Identify the retained disc once.
            primary = identify(hashFile(game / "disc.iso")).lang;
            commitText(game / "primary", primary);
        }
    }
    bool ready(const Edition &ed, bool verify = false) const {
        const auto dir = slot(ed), disc = dir / "disc.iso", player = dir / playName, marker = stamp(dir);
        noLink(disc);
        noLink(player);
        noLink(marker);
        if (!fs::is_regular_file(marker) || !fs::is_regular_file(player) ||
            !fs::is_regular_file(disc) || fs::file_size(disc) != ed.bytes) return false;
#ifndef _WIN32
        if (access(player.c_str(), X_OK)) return false;
#endif
        const auto binary = launch::preparedHash(marker, build, ed.hash);
        return !binary.empty() && (!verify || hashFile(player) == binary);
    }
    // Verify before changing any installed language. Failed additions leave
    // the existing library playable, even if the compiler was interrupted.
    string install(SetupTransaction &update, Path input, const string &expected = "") {
        cout << "progress 0.01 Checking disc" << endl;
        if (!fs::is_regular_file(input)) throw invalid_argument("Select a PS2 ISO or CHD first.");
        const Path staged = game / "incoming.iso";
        if (fs::weakly_canonical(input) == fs::weakly_canonical(staged))
            throw invalid_argument("Choose the original disc.");
        noLink(staged);
        fs::remove(staged);
        char magic[8]{};
        ifstream(input, ios::binary).read(magic, 8);
        if (string(magic, 8) == "MComprHD") {
            cout << "progress 0.04 Reading CHD" << endl;
            if (run({root / unpackName, fs::absolute(input), staged}))
                throw invalid_argument("Cannot unpack CHD. Check the file and free space.");
            input = staged;
        }
        const auto &ed = identify(hashFile(input));
        if (!expected.empty() && expected != ed.lang)
            throw invalid_argument("Expected a " + byLanguage(expected).name + " disc.");
        cout << "progress 0.15 Verified " << ed.lang << " " << ed.hash << endl;
        if (primary.empty()) primary = ed.lang;
        const auto dir = slot(ed), disc = dir / "disc.iso", player = dir / playName;
        fs::create_directories(dir);
        const bool built = ready(ed, true);
        const bool retained = fs::is_regular_file(disc) && (fs::equivalent(input, disc) || hashFile(disc) == ed.hash);
        if (built && retained) {
            fs::remove(staged);
            cout << "progress 0.96 Already built" << endl;
            return ed.lang;
        }
        if (!retained && input != staged) {
            fs::copy_file(input, staged);
#ifdef _WIN32
            fs::permissions(staged, fs::perms::owner_write, fs::perm_options::add);
#endif
            if (hashFile(staged) != ed.hash) throw invalid_argument("Input changed during copy.");
            input = staged;
        }
        const auto temp = cache / "building";
        noLink(temp);
        fs::remove_all(temp);
        fs::create_directories(temp);
        compileGame(ed, input, root, temp);
        update.protect(stamp(dir));
        if (!retained) {
            update.protect(disc);
            fs::rename(staged, disc);
        } else fs::remove(staged);
        update.protect(player);
        fs::rename(temp / playName, player);
        fs::remove_all(temp);
        if (primary == ed.lang && !fs::exists(game / "primary")) {
            update.protect(game / "primary");
            commitText(game / "primary", primary);
        }
        vector<Path> obsolete;
        for (const auto &entry : fs::directory_iterator(dir)) {
            const auto name = entry.path().filename().string();
            if (name.starts_with("ready-") && name.size() > 6 &&
                name.find_first_not_of("0123456789", 6) == string::npos &&
                !entry.is_symlink() && entry.is_regular_file() && entry.file_size() < 256 &&
                readText(entry.path()).starts_with(name.substr(6) + "\n"))
                obsolete.push_back(entry.path());
        }
        for (const auto &file : obsolete) update.protect(file);
        commitText(stamp(dir), launch::receipt(build, ed.hash, hashFile(player)));
        cout << "progress 0.96 Built " << ed.name << endl;
        return ed.lang;
    }
};

// An optional, local translation names the exact edition it was authored for.
// List only data packs. All member names and lengths are checked again at use.
bool packId(const string &id) {
    return id.starts_with("x-") && id.size() > 2 && id.size() <= 16 &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == string::npos;
}
map<string, const Edition *> discoverPacks(const Path &folder) {
    map<string, const Edition *> packs;
    noLink(folder);
    fs::create_directories(folder);
    for (const auto &item : fs::directory_iterator(folder)) {
        if (item.is_symlink() || !item.is_directory()) continue;
        auto filename = item.path().filename().u8string();
        string id(filename.begin(), filename.end());
        if (!packId(id)) continue;
        const auto index = item.path() / "base.sha256";
        if (fs::is_symlink(index) || !fs::is_regular_file(index) || fs::file_size(index) > 66) continue;
        string digest;
        ifstream(index) >> digest;
        for (const auto &ed : editions)
            if (digest == ed.hash) packs.emplace(id, &ed);
    }
    return packs;
}

#include "kana.hpp"
void withKana(Path &disc, const Library &library, const Edition &en) {
    const auto &ja = byLanguage("ja");
    if (!library.ready(ja)) throw runtime_error("Install Japanese first or turn off --kana.");
    const auto japanese = library.slot(ja) / "disc.iso";
    if (hashFile(japanese) != ja.hash || hashFile(disc) != en.hash)
        throw runtime_error("Disc changed. Repeat setup.");
    auto font = [](const Path &path, const Edition &ed) {
        auto [offset, length] = resourceIndex(path, ed).at("DATA/FONT/dq5.msf");
        if (length > 1024 * 1024) throw runtime_error("Unexpected font size.");
        string bytes(length, 0);
        if (!ifstream(path, ios::binary).seekg(offset).read(bytes.data(), length))
            throw runtime_error("Cannot read local font.");
        return bytes;
    };
    string english = font(disc, en);
    if (!addKana(english, font(japanese, ja))) throw runtime_error("Unsupported font layout.");
    const Path source = library.cache / "kana-source";
    noLink(source);
    fs::remove_all(source);
    fs::create_directories(source / "DATA/FONT");
    writeText(source / "DATA/FONT/dq5.msf", english);
    modImage(disc, en, source, library.cache / "kana-images", true);
}

// Fork a formatted card once. The session lock is held, and publication must
// fail if any file appeared at the destination during verification.
void importCard(const Path &source, const Path &target) {
    noLink(source.parent_path());
    noLink(source);
    for (auto name : {"card.ps2", "backups", "card.backups", "recovery", "before-delete", "expanded-logs"}) {
        auto path = target.parent_path() / name;
        if (fs::is_symlink(path) || fs::exists(path))
            throw runtime_error("Destination already has card data. Nothing was overwritten.");
    }
    if (!card_health::valid(source, false) || fs::hard_link_count(source) != 1)
        throw runtime_error("Expected a formatted source card.");
    const auto digest = hashFile(source);
    auto tmp = target.parent_path() / "import.tmp";
    noLink(tmp);
    fs::remove(tmp);
    fs::copy_file(source, tmp);
    if (hashFile(tmp) != digest || hashFile(source) != digest)
        throw runtime_error("Source changed during card copy.");
#ifdef _WIN32
    if (!MoveFileW(tmp.c_str(), target.c_str())) throw runtime_error("Cannot install new card.");
#else
    fs::create_hard_link(tmp, target);
    fs::remove(tmp);
#endif
    cout << "Independent experimental copy " << digest << ". Names may be missing or truncated. "
            "Use a new slot when saving. Cards will not sync." << endl;
}
