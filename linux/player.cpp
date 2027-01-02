// Portable player entry. Only an explicit DS import can request optional art.
#include <sys/stat.h>
#include "options.hpp"
#include "card_health.hpp"
#ifndef _WIN32
#include <openssl/evp.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#endif
#include <filesystem>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <memory>
#include <string>
#include <vector>
namespace fs = std::filesystem;
using namespace std;
using Path = fs::path;

#ifdef _WIN32
#include "../windows/platform.hpp"
constexpr auto playName = "play.exe";
#else
Path fromText(const string &s) { return s; }
constexpr auto playName = "play";
string hashFile(const Path &file) {
    ifstream in(file, ios::binary);
    in.exceptions(ios::badbit);
    if (!in)
        throw runtime_error("Cannot read " + file.string());
    unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!ctx || !EVP_DigestInit_ex(ctx.get(), EVP_sha256(), nullptr))
        throw runtime_error("No SHA-256");
    vector<char> buf(1 << 20);
    while (in) {
        in.read(buf.data(), buf.size());
        if (!EVP_DigestUpdate(ctx.get(), buf.data(), in.gcount()))
            throw runtime_error("SHA-256 update failed");
    }
    unsigned char digest[32];
    if (!EVP_DigestFinal_ex(ctx.get(), digest, nullptr))
        throw runtime_error("SHA-256 failed");
    string value;
    for (unsigned byte : digest) {
        value += "0123456789abcdef"[byte >> 4];
        value += "0123456789abcdef"[byte & 15];
    }
    return value;
}

#endif

struct Edition {
    string lang, name, hash, elf;
    unsigned sector;
    uintmax_t bytes;
};
const Edition editions[] = {
#define EDITION(lang, name, disc, elf, sector, size) {lang, name, disc, elf, sector, size},
#include "editions.inc"
#undef EDITION
};
const Edition &identify(const string &hash) {
    for (const auto &ed : editions)
        if (hash == ed.hash)
            return ed;
    throw invalid_argument("Unknown logical disc SHA-256. Use Japan, Chinese patch, English v1.2 DQ, Arabic patch, Spanish v1.0.2, Italian v1.3 or Korean patch v1.3.");
}

#ifndef _WIN32
string env(const char *key) {
    const char *s = getenv(key);
    return s ? s : "";
}
void put(const char *key, const Path &value) {
    if (setenv(key, value.c_str(), 1))
        throw runtime_error("Cannot configure environment");
}
void execute(vector<string> args) {
    vector<char *> ptr;
    for (auto &s : args)
        ptr.push_back(s.data());
    ptr.push_back(nullptr);
    execv(ptr[0], ptr.data());
    throw runtime_error("Cannot run " + args[0]);
}
// Steam can interrupt both the launcher and SDL. Keep the launcher and
// session lock alive until the player has flushed its card and closed the
// window. Only the game uses this path, never preparation or compilers.
struct StopSignals {
    sigset_t watched{}, saved{};
    bool active;

    explicit StopSignals(bool watch) : active(watch) {
        if (!active) return;
        sigemptyset(&watched);
        for (int sig : {SIGINT, SIGTERM, SIGCHLD})
            sigaddset(&watched, sig);
        if (sigprocmask(SIG_BLOCK, &watched, &saved))
            throw runtime_error("Cannot monitor game shutdown");
    }
    void restore() {
        if (active) sigprocmask(SIG_SETMASK, &saved, nullptr);
        active = false;
    }
    ~StopSignals() { restore(); }

    bool wait(pid_t pid, int &status) {
        bool stopping = false;
        for (;;) {
            pid_t done = waitpid(pid, &status, WNOHANG);
            if (done == pid) return stopping;
            if (done < 0 && errno != EINTR) throw runtime_error("Cannot wait for the game");
            // Keep a bounded poll in case an inherited SIGCHLD disposition
            // suppresses the notification. Do not perform I/O in a handler.
            const timespec timeout{1, 0};
            int sig = sigtimedwait(&watched, nullptr, &timeout);
            if (sig < 0 && errno != EINTR && errno != EAGAIN) throw runtime_error("Cannot monitor game signals");
            if (!stopping && (sig == SIGINT || sig == SIGTERM)) {
                stopping = true;
                kill(pid, sig);
                cerr << "[exit] Steam stop requested, waiting for player" << endl;
            }
        }
    }
};
int run(const vector<string> &args, bool watch = false) {
    StopSignals signals(watch);
    auto pid = fork();
    if (pid < 0)
        throw runtime_error("Could not create worker");
    if (!pid) {
        if (watch) {
            // A launcher started by a background shell can inherit SIG_IGN.
            // SDL only installs its graceful quit handler for default signals.
            struct sigaction defaults{};
            defaults.sa_handler = SIG_DFL;
            sigemptyset(&defaults.sa_mask);
            if (sigaction(SIGINT, &defaults, nullptr) || sigaction(SIGTERM, &defaults, nullptr))
                _exit(127);
            sigdelset(&signals.saved, SIGINT);
            sigdelset(&signals.saved, SIGTERM);
        }
        signals.restore();
        try {
            execute(args);
        } catch (exception &e) {
            cerr << e.what() << endl;
        }
        _exit(127);
    }
    int status;
    if (watch) {
        const bool stopping = signals.wait(pid, status);
        const int code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        cerr << "[exit] player closed, status " << code << endl;
        return stopping && code == 86 ? 0 : code;
    }
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR)
            throw runtime_error("Worker failed");
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
}
#endif
#include "build.hpp"
// A PCSX2 texture pack: --textures, mods/textures, or a folder named in
// textures.txt inside mods or beside the player.
Path texturePack(Path from, const Path &mods, const Path &root) {
    if (from.empty() && fs::is_directory(mods / "textures")) from = mods / "textures";
    for (const auto &note : {mods / "textures.txt", root / "textures.txt"}) {
        if (!from.empty() || !fs::is_regular_file(note)) continue;
        string line;
        ifstream in(note);
        getline(in, line);
        if (line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
        const char *blank = " \t\r\"";
        line.erase(0, line.find_first_not_of(blank));
        line.erase(line.find_last_not_of(blank) + 1);
        if (line.empty()) continue;
        from = note.parent_path() / fromText(line);
        if (!fs::is_directory(from)) {
            cerr << "Texture folder not found: " << line << endl;
            return {};
        }
    }
    // The folder PCSX2 keeps for a game holds the images one level down.
    if (!from.empty() && fs::is_directory(from / "replacements")) from /= "replacements";
    return from;
}

#include "mods.hpp"
#include "languages.hpp"
#include "snapshots.hpp"
#include "extras/install.hpp"
#include "extras/dialogs.hpp"
#include "cards.hpp"
#include "progress.hpp"
#include "manager.hpp"

Path portableData(const Path &root) {
    auto folder = root;
#ifndef _WIN32
    // An AppImage runs AppRun from a temporary mount. Ignore variables
    // inherited from an unrelated AppImage that started a standalone player.
    const Path image = env("APPIMAGE"), appDir = env("APPDIR");
    std::error_code ec;
    if (image.is_absolute() && appDir.is_absolute() && fs::equivalent(root, appDir, ec))
        folder = image.parent_path();
#endif
    if (fs::is_regular_file(folder / "portable.txt"))
        return folder / "recompdata";
    return {};
}

struct InvalidCartridge : invalid_argument { using invalid_argument::invalid_argument; };
#include <cmath>

#ifdef _WIN32
int wmain(int argc, wchar_t **argsW) try {
    vector<string> argv;
    for (int i = 0; i < argc; ++i) argv.push_back(utf8(argsW[i]));
    Path root = programRoot(), input, data;
#else
int main(int argc, char **argv) try {
    umask(0077);
    Path root = fs::canonical("/proc/self/exe").parent_path(), input, data;
#endif
    const bool controlled = !env("RECOMPLAUNCHER_DATA").empty();
    bool interactive = false;
    bool offline = false, ask = false;
    Path cartridge, art;
    launch::Plan session;
    bool setup = false, configured = false, listLanguages = false;
    string language;
    vector<string> options;
    for (int i = 1; i < argc; ++i) {
        string arg(argv[i]);
        if (session.consume(arg, [&] {
                if (++i >= argc) throw invalid_argument("Missing value for " + arg);
                return string(argv[i]);
            })) {
            configured = true;
            continue;
        }
        auto file = [&](Path &path) {
            const auto eq = arg.find('=');
            if (!path.empty() || (eq == string::npos && i + 1 == argc))
                throw invalid_argument("Choose one file for " + arg.substr(0, eq));
            path = fromText(eq == string::npos ? string(argv[++i]) : arg.substr(eq + 1));
            if (path.empty()) throw invalid_argument("A file path is required.");
        };
        auto suffix = fs::path(fromText(arg)).extension().u8string();
        if (argc == 2 && !controlled && !arg.starts_with("-") &&
            (suffix == u8".nds" || suffix == u8".NDS" || suffix == u8".7z" || suffix == u8".7Z")) {
            cartridge = fromText(arg);
            ask = true;
        } else if (arg == "--ds" || arg.starts_with("--ds=") || arg.starts_with("--import-ds="))
            file(cartridge);
        else if (arg == "--import-ds") {
            if (i + 1 < argc && !string(argv[i + 1]).starts_with("--"))
                file(cartridge);
            else ask = true;
        } else if (arg == "--art" || arg.starts_with("--art="))
            file(art);
        else if (arg == "--offline")
            offline = true;
        else if (arg == "--list-languages")
            listLanguages = true;
        else if (arg == "--language" || arg.starts_with("--language=")) {
            if (!language.empty() || (arg == "--language" && i + 1 == argc))
                throw runtime_error("Specify --language ja, zh, en, ar, es, it or ko once.");
            language = arg == "--language" ? string(argv[++i]) : arg.substr(11);
            if (!packId(language)) byLanguage(language);
        } else if (arg == "--prepare")
            setup = true;
        else if (arg == "--game" || arg.starts_with("--game=")) {
            if (!input.empty() || (arg == "--game" && i + 1 == argc))
                throw invalid_argument("Specify one disc per setup.");
            input = fromText(arg == "--game" ? string(argv[++i]) : arg.substr(7));
        } else if (arg.starts_with("--data="))
            data = fromText(arg.substr(7));
        else if (arg == "--data" && i + 1 < argc)
            data = fromText(argv[++i]);
        else if (arg == "--help") {
            cout << "dq5 --list-languages [--data=DIR]\n"
                    "dq5 --language ja|zh|en|ar|es|it|ko|x-ID [--kana] (remember language for next launch)\n"
                    "dq5 [--language ID] --export-progress NEW_DIR | --import-progress DIR\n"
                    "dq5 --language TARGET --import-card-from SOURCE [--accept-name-loss] (empty target only)\n"
                    "dq5 --prepare [--game=DISC] [--ds=FILE] [--data=DIR] (omit DISC to reuse your copy)\n"
                    "dq5 --import-ds [FILE.nds|FILE.7z] [--art=DIR] [--offline] [--data=DIR]\n"
                    "dq5 --art=DIR [--data=DIR] (install verified local companion art)\n"
                    "dq5 [--data=DIR] [--mode native|hd|240p|240i] [--crt] [--wide|--compat] [--ui-layout wide|compat] "
                    "[--translation original|ds-en] [--font-style hd|ds] [--font-size 85|100|110|120] [--fps 60|30|90|120|144|165|240|unlimited] [--fullscreen] [--r3-speed]\n"
                 << "    [--encounter-rate N] [--drop-rate N] [--recruit-rate N]  N = 0|0.25|0.5|1|2|4|8|16|max\n"
                 << "    [--exp 1..8] [--gold 1..8] [--game-speed 1..8]\n"
                 << "    [--crt-preset hyllian|zfast-crt|crt-beans-fast-rgb|crt-beans-rgb|crt-guest-advanced]\n"
                 << "    [--models | --model SLUG] [--mods | --mod DIR] [--textures DIR] [--keys FILE] [--crt-template FILE] [--scan 0..1] [--mask 0..1]\n"
                 << "    [--resume [--keep-current-card]] [--list-backups | --restore-card SHA256]\n"
                 << "Place portable.txt beside the player to use its recompdata folder.\n"
                 << "RECOMPLAUNCHER_DATA takes priority, followed by --data, then portable.txt.\n";
            return 0;
        } else
            options.push_back(arg);
    }
    const bool importing = ask || !cartridge.empty() || !art.empty();
    if (offline && !importing)
        throw invalid_argument("Use --offline with --import-ds or --art.");
    if (importing && (configured || listLanguages || !language.empty() || !options.empty() ||
                      (ask && controlled)))
        throw invalid_argument("Add DS content separately from play options.");
    if (!setup && !input.empty())
        throw invalid_argument("Use --prepare --game=DISC to change edition.");
    if (listLanguages && (!language.empty() || configured || setup || !options.empty()))
        throw runtime_error("Use --list-languages on its own or with --data.");
    if (setup && (configured || !options.empty() || !language.empty()))
        throw runtime_error("Use only disc, DS, art and data options during setup.");
    // Launch options (including Steam's fullscreen and data arguments) must
    // not prevent a standalone first launch or an offline library upgrade.
    interactive = !controlled && !setup && !importing && !listLanguages && language.empty() && options.empty();
    if (controlled)
        data = fromText(env("RECOMPLAUNCHER_DATA"));
    if (data.empty())
        data = portableData(root);
    if (data.empty()) {
#ifdef _WIN32
        if (env("LOCALAPPDATA").empty()) throw runtime_error("Set --data to a writable directory.");
        data = fromText(env("LOCALAPPDATA")) / "Bianca";
#else
        Path home = env("XDG_DATA_HOME");
        if (home.empty())
            home = Path(env("HOME")) / ".local/share";
        data = home / "dq5-pc";
#endif
    }
    data = fs::weakly_canonical(fs::absolute(data));
    for (auto name : {"game", "cache", "logs", "saves", "mods"})
        fs::create_directories(data / name);
#ifdef _WIN32
    if (ownFile(data / "session.lock") == INVALID_HANDLE_VALUE) {
#else
    int lock = open((data / "session.lock").c_str(), O_CREAT | O_NOFOLLOW | O_WRONLY, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) {
#endif
        cerr << "Data folder busy or locked\n";
        return 4;
    }
    for (auto dir : {"cache", "saves", "mods"}) noLink(data / dir);
    auto game = data / "game", cache = data / "cache", logs = data / "logs";
    put("XDG_CACHE_HOME", cache);
    put("TMPDIR", cache);
#ifdef _WIN32
    put("TMP", cache);
    put("TEMP", cache);
    // The bundled shaders are tested with Vulkan. DX12 can initialize and then fail at pipeline creation.
    put("PS2_GPU_BACKEND", "vulkan");
#else
    const string oldPath = env("LD_LIBRARY_PATH");
    put("LD_LIBRARY_PATH", (root / "usr/lib").string() + (oldPath.empty() ? "" : ":" + oldPath));
#endif
    const string build = to_string(DQ5_BUILD) + "\n";
    if (readText(root / "version") != build)
        throw runtime_error("Mismatched player and toolchain.");
    Library library{game, root, cache, to_string(DQ5_BUILD), {}};
    library.open();
    auto remembered = library.readChoice();
    string requestedImport;
    if (remembered.starts_with("add-")) {
        requestedImport = byLanguage(remembered.substr(4)).lang;
        remembered = library.primary;
        noLink(game / "last-played");
        ifstream(game / "last-played") >> remembered;
    }
    const auto packs = discoverPacks(data / "languages");
    if (packId(remembered) && !packs.contains(remembered)) remembered = library.primary;
    const auto complete = game / ("library-" + library.build);
    noLink(complete);
    if (interactive && (library.primary.empty() || !requestedImport.empty())) {
        if (!requestedImport.empty()) commitText(library.choice(), remembered);
        input = setupui::pick(setupui::disc);
        if (input.empty()) return 0;
        if (library.primary.empty())
            cartridge = setupui::offer();
        setup = true;
    }
    if (interactive && !fs::is_regular_file(complete)) {
        if (!setup && !library.primary.empty() && !fs::exists(game / "companions"))
            cartridge = setupui::offer();
        setup = true;
    }
    if (ask && cartridge.empty()) {
        cartridge = setupui::pick(setupui::cartridge);
        if (cartridge.empty()) return 0;
    }
    auto install = [&] {
        if (cartridge.empty() && art.empty()) return;
        auto import = [&] { extras::Install(game, cache, root).run(cartridge, art, offline); };
        try {
            import();
        } catch (const invalid_argument &error) {
            if (!interactive && !ask) {
                throw InvalidCartridge(error.what());
            }
            setupui::warn(error.what());
            if (!interactive) throw;
        } catch (const runtime_error &error) {
            if (!interactive && !ask) throw;
            if (setupui::question(string(error.what()) + "\n\nUse a local copy of the art instead?")) {
                auto chosen = setupui::pick(setupui::art);
                if (!chosen.empty()) {
                    art = chosen.parent_path();
                    import();
                    return;
                }
            }
            if (!interactive) throw;
        }
    };
    if (importing && !setup) {
        install();
        if (ask)
            setupui::info("DS content installed. Start a new adventure and choose Remaster.");
        return 0;
    }
    if (setup) {
        if (library.primary.empty() && input.empty())
            throw invalid_argument("Select a PS2 ISO or CHD first.");
        SetupTransaction update(game);
        update.protect(complete);
        string added;
        if (!input.empty()) added = library.install(update, input, requestedImport);
        for (const auto &ed : editions) {
            if (added == ed.lang) continue;
            const auto copy = library.slot(ed) / "disc.iso";
            if (!fs::is_regular_file(copy) && library.primary != ed.lang) continue;
            if (!library.ready(ed, true) || (input.empty() && ed.lang == library.primary))
                library.install(update, copy, ed.lang);
        }
        if (!added.empty()) remembered = added;
        if (remembered.empty()) remembered = library.primary;
        if (!packs.contains(remembered) && !library.ready(byLanguage(remembered))) remembered = library.primary;
        if (!cartridge.empty() || !art.empty())
            cout << "progress 0.97 Preparing optional content" << endl;
        install();
        update.protect(library.choice());
        commitText(library.choice(), remembered);
        commitText(complete, library.primary);
        update.commit();
        cout << "progress 1 Ready to play" << endl;
        if (!interactive) return 0;
    }
    string menu;
    for (const auto &entry : editions) {
        const bool present = library.ready(entry);
        if (listLanguages)
            cout << entry.lang << " " << entry.name << (present ? " installed" : " not installed")
                 << (remembered == entry.lang ? " (selected)" : "") << endl;
        menu += entry.lang + " " + entry.name + (present ? " 1 " : " 0 ");
        const auto dir = data / "mods" / entry.lang;
        noLink(dir);
        fs::create_directories(dir);
    }
    for (const auto &[id, base] : packs) {
        bool present = library.ready(*base);
        menu += id + " " + id + (present ? " 1 " : " 0 ");
        if (listLanguages)
            cout << id << " based on " << base->name << (present ? " installed" : " needs base")
                 << (remembered == id ? " (selected)" : "") << endl;
    }
    if (listLanguages) return 0;
    const bool pinned = !language.empty();
    if (language.empty()) language = remembered;
    if (language.empty()) throw runtime_error("Run dq5 --prepare --game=DISC first.");
    const bool pack = packId(language);
    if (pack && !packs.contains(language)) throw runtime_error("Missing language pack or invalid base.sha256.");
    const auto &ed = pack ? *packs.at(language) : byLanguage(language);
    if (!library.ready(ed, true)) {
        cerr << ed.name << " is not ready. Use Game Settings > Change > Set Up with its disc, "
             << "or run dq5 --prepare --game=DISC." << endl;
        return 5;
    }
    auto disc = library.slot(ed) / "disc.iso", player = library.slot(ed) / playName;
    bool listing = false, resume = false, keep = false;
    bool kana = false;
    string importFrom, restore;
    Path keys, custom, mod, transfer, textures;
    bool exporting = false, acceptLoss = false;
    for (size_t i = 0; i < options.size(); ++i) {
        const auto &arg = options[i];
        if (arg == "--keys" && i + 1 < options.size())
            keys = fromText(options[++i]);
        else if (arg == "--crt-template" && i + 1 < options.size())
            custom = fromText(options[++i]);
        else if (arg == "--kana")
            kana = true;
        else if (arg == "--accept-name-loss")
            acceptLoss = true;
        else if (arg == "--import-card-from" && i + 1 < options.size())
            importFrom = byLanguage(options[++i]).lang;
        else if ((arg == "--export-progress" || arg == "--import-progress") && i + 1 < options.size()) {
            if (!transfer.empty() || options[i + 1].empty()) throw runtime_error("Specify one progress folder.");
            exporting = arg == "--export-progress";
            transfer = fs::absolute(fromText(options[++i])).lexically_normal();
            if (transfer.filename().empty()) transfer = transfer.parent_path();
        } else if (arg == "--list-backups")
            listing = true;
        else if (arg == "--restore-card" && i + 1 < options.size() && !options[i + 1].empty())
            restore = options[++i];
        else if (arg == "--resume")
            resume = true;
        else if (arg == "--keep-current-card")
            keep = true;
        else if (arg == "--mods") {
            mod = data / "mods" / ed.lang;
            // A v002 installation's unqualified DATA belongs only to the original disc.
            if (ed.lang == library.primary && !fs::exists(mod / "DATA") && fs::exists(data / "mods/DATA"))
                mod = data / "mods";
        }
        else if (arg == "--mod" && i + 1 < options.size())
            mod = fromText(options[++i]);
        else if (arg == "--textures" && i + 1 < options.size()) {
            textures = fs::absolute(fromText(options[++i]));
            if (!fs::is_directory(textures)) throw runtime_error("The texture folder is missing.");
        }
        else
            throw runtime_error("Unknown argument " + arg);
    }
    const auto display = custom.empty() ? launch::Display::standard : launch::Display::custom;
    session.validate(display);
    if (!transfer.empty() && (listing || !restore.empty() || resume || !importFrom.empty() || configured))
        throw runtime_error("Transfer progress separately from play and card management.");
    if (listing && !restore.empty())
        throw runtime_error("List and restore are separate operations.");
    if (keep && !resume)
        throw runtime_error("--keep-current-card requires --resume");
    if (resume && (listing || !restore.empty()))
        throw runtime_error("Card management runs separately from the game.");
    const auto originalDisc=disc, originalKeys=keys, originalMod=mod;
    const auto initialModel=session.model;
    const Path config=data/"saves"/ed.lang;
    noLink(config);
    fs::create_directories(config);
    const auto initialDir=fs::current_path();
    const bool canMods=!pack && !kana && originalMod.empty() && importFrom.empty();
    string result;
    for (;;) {
    fs::current_path(initialDir);
    keys=originalKeys;
    disc=originalDisc;
    mod=originalMod;
    session.model=initialModel;
    const auto resource=canMods?manager::choice(config/"resource"):string();
    if (!resource.empty()) {
        mod=data/"mods"/ed.lang;
        if(resource!="default") mod=mod/"packs"/resource;
    }
    if(session.model.empty() && importFrom.empty()) session.model=manager::choice(config/"model");
    if(initialModel.empty() && !session.model.empty() &&
       !manager::Menu::modelValid(data/"mods"/"models"/(session.model+".bmodel"))) {
        result="mod";
        session.model.clear();
    }
    Path save = data / "saves" / ed.lang, profile = cache / ed.lang / library.build;
    if (acceptLoss && importFrom.empty()) throw runtime_error("--accept-name-loss is only for --import-card-from.");
    if (!importFrom.empty() && (!pinned || pack || options.size() != (acceptLoss ? 3u : 2u) || configured || importFrom == language ||
                                !library.ready(byLanguage(importFrom))))
        throw runtime_error("Use --language TARGET --import-card-from SOURCE with two installed editions only.");
    if (pack && !mod.empty()) throw runtime_error("Turn off Mods before using a language pack.");
    if (pack) {
        mod = data / "languages" / language;
        save = save / "packs" / language;
        profile = profile / "packs" / language;
    }
    if (kana && (ed.lang == "en" || ed.lang == "es" || ed.lang == "it")) {
        if (!mod.empty()) throw runtime_error("Turn off Mods and language packs or disable --kana.");
        withKana(disc, library, ed);
        profile /= "kana";
    }
    // The kana image supplies additional glyphs, including a compact
    // tile also used as a space. Match uploads against that same font.
    const auto fontDisc = disc;
    if (!mod.empty()) {
        string id;
        try {
            if (!resource.empty() && fs::weakly_canonical(mod)!=mod) throw runtime_error("Linked resource directory.");
            id = modImage(disc, ed, mod, cache / "mods", pack);
        } catch (const exception &e) {
            if (resource.empty()) throw;
            cerr << e.what() << endl;
            commitText(config/"resource","");
            result="mod";
            continue;
        }
        save = pack ? save / id : save / "mods" / id;
        profile = pack ? profile / id : profile / "mods" / id;
    }
    if (fs::weakly_canonical(save)!=save) throw runtime_error("Linked profile.");
    manager::Menu deskMenu(data,save,profile,ed.lang,library.build,ed.hash,config);
    if (importFrom.empty()) {
        save=deskMenu.save;
        profile=deskMenu.profile;
    }
    auto card = save / "card.ps2", backups = save / "backups";
    if (fs::weakly_canonical(save) != fs::weakly_canonical(data) / save.lexically_relative(data) ||
        fs::is_symlink(backups))
        return 4;
    if (fs::is_symlink(save) || fs::is_symlink(card))
        return 4;
    fs::create_directories(save);
#ifdef _WIN32
    HANDLE cardLock = ownFile(save / "card.ps2.lock");
    if (cardLock == INVALID_HANDLE_VALUE)
#else
    int cardLock = open((save / "card.ps2.lock").c_str(), O_CREAT | O_NOFOLLOW | O_WRONLY | O_CLOEXEC, 0600);
    if (cardLock < 0 || flock(cardLock, LOCK_EX | LOCK_NB))
#endif
        return 4;
    if (!transfer.empty() || journey::occupied(save / ".incoming-progress")) {
        const auto where = snapshots::location(data, ed.lang, profile, library.build);
        progress::Profile moving{save, where, deskMenu.id, false};
        bool interrupted = journey::occupied(moving.pending());
        moving.finish();
        if (interrupted && !transfer.empty() && !exporting)
            throw runtime_error("Finished the interrupted transfer. No further import was performed.");
        if (!transfer.empty()) {
            auto records = snapshots::open(data, ed.lang, profile, library.build);
            moving.expansion = !extras::Install(game, cache, root).select(ed.lang).empty();
            if (exporting) moving.pack(transfer, records);
            else moving.unpack(transfer, records);
            return 0;
        }
    }
    if (!importFrom.empty()) {
        const auto source = data / "saves" / importFrom;
        noLink(source);
        noLink(source / "expanded-logs");
        if (journey::occupied(source / ".incoming-progress"))
            throw runtime_error("Finish the source profile transfer before copying its card.");
        if (fs::exists(source / "expanded-logs") && !fs::is_empty(source / "expanded-logs") &&
            extras::Install(game, cache, root).select(ed.lang).empty())
            throw runtime_error("Install DS content before copying this card.");
        const string warning = "Copy all adventure logs from " + importFrom + " to " + language +
            "? Names may have missing characters or be cut short. Location names may be unreadable. "
            "The two cards will not sync. Save to a new slot.";
        if (!acceptLoss && !setupui::question(warning)) {
            cerr << warning << "\nCancelled. No card changed. For unattended use, add --accept-name-loss." << endl;
            return 4;
        }
        importCard(source / "card.ps2", card);
        return 0;
    }
    // A deletion can follow several saves in one session. Index its exact
    // pre-delete image by digest alongside the ordinary startup backups.
    auto pending = save / "before-delete";
    if (!fs::is_symlink(pending) && fs::is_directory(pending)) {
        for (const auto &file : fs::directory_iterator(pending)) {
            if (file.is_symlink() || !file.is_regular_file() || file.path().extension() != ".ps2" ||
                !card_health::valid(file.path()) || fs::hard_link_count(file.path()) != 1) continue;
            fs::create_directories(backups);
            auto sum = hashFile(file.path());
            auto dest = backups / (sum + ".ps2");
            if (fs::is_symlink(dest)) continue;
            if (!fs::exists(dest)) fs::rename(file.path(), dest);
            else if (fs::is_regular_file(dest) && hashFile(dest) == sum) fs::remove(file.path());
        }
    }
    try {
        if (!cards::openProfile(save, listing, restore)) return 0;
    } catch (const exception &error) {
        const string message = string("Cannot open this save profile. ") + error.what();
        cerr << message << endl;
        if (!listing && restore.empty()) setupui::warn(message);
        return 4;
    }
    fs::create_directories(profile);
    if (!fs::exists(save / "keys.ini"))
        fs::copy_file(root / "keys.ini", save / "keys.ini");
    if (keys.empty())
        keys = save / "keys.ini";
    else {
        auto imported = save / "layouts" / (hashFile(keys) + ".ini");
        fs::create_directories(imported.parent_path());
        if (!fs::exists(imported))
            fs::copy_file(keys, imported);
        keys = imported;
    }
    unsetenv("BIANCA_MODEL");
    if (const auto pack = texturePack(textures, data / "mods", root); !pack.empty())
        put("BIANCA_TEXTURES", pack);
    if (!session.model.empty())
        put("BIANCA_MODEL", data / "mods" / "models" / (session.model + ".bmodel"));
    put("PS2_KEYS", keys);
    put("BIANCA_CONTROLS", originalKeys.empty() ? data / "controls.ini" : data / "layouts" / keys.filename());
    if (originalKeys.empty()) put("BIANCA_LAYOUT_ROOT", data / "saves");
    else unsetenv("BIANCA_LAYOUT_ROOT");
    snapshots::Library librarySaves;
    try {
        librarySaves = snapshots::open(data, ed.lang, profile, library.build);
    } catch (const exception &err) {
        cerr << err.what() << endl;
        setupui::warn("Cannot open the quick save folder. Check disk space and folder permissions. "
                      "No game was started.");
        return 4;
    }
    unsetenv("BIANCA_SAVE_WARNING");
    if (!librarySaves.warning.empty()) put("BIANCA_SAVE_WARNING", librarySaves.warning);
    const auto &newest = librarySaves.newest;
    if (resume && newest.empty() && librarySaves.warning.empty())
        throw runtime_error("No quick save for this profile.");
    if (librarySaves.preventResume || newest.empty()) resume = false;
    if (resume) {
        const auto copy = snapshots::sidecar(newest);
        if (!keep && (fs::is_symlink(copy) || !fs::is_regular_file(card) || !fs::is_regular_file(copy) ||
                      hashFile(card) != hashFile(copy))) {
            cerr << "Card differs or cannot be verified. Resume cancelled. Use --resume --keep-current-card to "
                    "continue."
                 << endl;
            resume = false;
            if (librarySaves.warning.empty()) put("BIANCA_SAVE_WARNING", "card");
        }
    }
    put("PS2_WINDOW_TITLE", "Dragon Quest V [" + language + "]");
    session.configure(display, [](const char *key, const string &value) { put(key, value); },
                      [](const char *key) { unsetenv(key); });
    const auto source = readText(custom.empty() ? root / "display.wgsl" : custom);
    auto shader = [&](bool filter) {
        auto text = session.shader(source, filter);
        auto target = profile / (filter ? "crt.wgsl" : "display.wgsl");
        writeText(target, text);
        return target;
    };
    if (!custom.empty())
        put("PS2_BLIT_SHADER", shader(false));
    put("DQ5_CRT_SHADER", shader(true));
    if (custom.empty()) put("DQ5_CRT_DIR", root / "crt");
    const bool launcher = controlled;
    const auto ui = game / "hd-ui";
    const auto bank = ui / (language + ".bhd");
    if (env("BIANCA_HD_UI").empty() && fs::is_regular_file(bank)) {
        put("BIANCA_HD_UI", bank);
        if (env("PS2_TEX_OVERRIDE_DIR").empty() && env("PS2_TEX_OVERRIDES").empty() &&
            fs::is_regular_file(ui / "motifs" / "textures_index.tsv")) {
            put("PS2_TEX_OVERRIDE_DIR", ui / "motifs");
            put("PS2_TEX_OVERRIDE_ALL", "1");
        }
    }
    if (env("BIANCA_HD_UI").empty() && fs::is_regular_file(root / "fonts.bft")) {
        put("BIANCA_HD_UI", root / "fonts.bft");
        put("BIANCA_FONT_DISC", fontDisc);
        put("BIANCA_FONT_LANGUAGE", language);
    }
    put("BIANCA_LOG_DISC", disc);
    put("BIANCA_COMMAND_FONT", root / "fonts.bft");
    put("BIANCA_COMPANION_FONT", root / "companions.bft");
    put("BIANCA_COMPANION_TEXT", data / "languages");
    put("DQ5_LANGUAGE", language);
    put("DQ5_LANGUAGES", menu);
    put("DQ5_LANGUAGE_FILE", library.choice());
    auto companions = extras::Install(game, cache, root);
    const bool compatible = ed.lang == "ja" || ed.lang == "en";
    const bool available = compatible && companions.hasEnglish();
    const bool external = controlled || session.get("--translation").supplied;
    const bool requested = session.dsEnglish(keys, controlled, available);
    const auto script = companions.select(requested ? "en" : ed.lang);
    const bool ready = available && !script.empty();
    if (requested && !ready && external) {
        const string reason = compatible ? "Import your US DS game again to enable DS English."
                                         : "DS English requires the Japanese or English PS2 edition.";
        if (!controlled && argc > 1 && !env("SteamGameId").empty()) setupui::warn(reason);
        throw runtime_error(reason);
    }
    const bool dsEnglish = requested && ready;
    put("BIANCA_TRANSLATION", dsEnglish ? "ds-en" : "original");
    put("DQ5_TRANSLATION_STATUS", !compatible ? "disc" : !ready ? "import" :
                                  external ? "external" : "available");
    deskMenu.list(canMods,session.model,initialModel.empty(),resource,!script.empty());
    if(result.empty()) unsetenv("BIANCA_RESULT");
    else put("BIANCA_RESULT",result);
    put("BIANCA_DS_DISABLED", script.empty() ? "1" : "0");
    if (!script.empty())
        put("BIANCA_DS", script);
    unsetenv("DQ5_LANGUAGE_PINNED");
    unsetenv("DQ5_PICK_DISC");
    if (launcher && pinned) put("DQ5_LANGUAGE_PINNED", "1");
    put("DQ5_IMPORT_HINT", launcher ? "Game Settings > Change > Set Up with this disc" :
                                    "Add with ./dq5 --prepare --game=DISC");
#ifdef _WIN32
    if (!launcher) {
        put("DQ5_PICK_DISC", "1");
        put("DQ5_IMPORT_HINT", "Enter/A: pick disc next start   Esc: cancel");
    }
#endif
    commitText(game / "last-played", language);
    if (library.readChoice() != language) commitText(library.choice(), language);
    put("PS2_NO_LOG_COPY", "1");
    for (int n = 3; n > 0; --n) {
        auto prev = logs / ("run" + to_string(n - 1) + ".log");
        if (fs::exists(prev))
            fs::rename(prev, logs / ("run" + to_string(n) + ".log"));
    }
#ifdef _WIN32
    setLog(logs / "run0.log");
#else
    int log = open((logs / "run0.log").c_str(), O_CREAT | O_TRUNC | O_NOFOLLOW | O_WRONLY, 0600);
    if (log < 0)
        throw runtime_error("Cannot write game log");
    dup2(log, STDERR_FILENO);
    close(log);
#endif
    fs::current_path(profile);
    cerr << "Play " << language << " mode=" << session.mode() << " wide=" << session.wide << " crt=" << session.filtered()
         << " fullscreen=" << session.full << " r3_speed=" << session.r3 << endl;
#ifdef _WIN32
    vector<Path> args = {
#else
    vector<string> args = {
#endif
        player, "--disc", disc, "--game-dir", profile, "--quick-dir", librarySaves.dir.parent_path(),
        "--memcard", card, session.full ? "--fullscreen" : "--window"};
    if (resume)
        args.insert(args.end(), {"--load-state", newest});
#ifdef _WIN32
    // The runtime takes its own card lock. The session lock remains held throughout play.
    CloseHandle(cardLock);
#else
    close(cardLock);
#endif
    // Only the confirmed Return to main menu command requests a fresh boot.
    // Keep the session lock, but never load a snapshot again on restart.
#ifndef _WIN32
    const bool steam = !env("SteamGameId").empty() &&
                       (env("SteamDeck") == "1" || !env("GAMESCOPE_WAYLAND_DISPLAY").empty());
    if (steam) put("BIANCA_STEAM_HANDOFF", "1");
    else unsetenv("BIANCA_STEAM_HANDOFF");
#endif
    for (;;) {
#ifdef _WIN32
        int status = run(args);
#else
        int status = run(args, steam);
#endif
        // A bad interior section may pass the cheap envelope check. Discard
        // the failed process and show recovery advice in a clean game.
        if (status == 88) {
            try {
                deskMenu.apply(!script.empty());
                result="ok";
            } catch (const exception &e) {
                cerr << "[manager] " << e.what() << endl;
                string reason=e.what();
                result=reason.find("model mod")!=string::npos?"mod":reason.find("disc language")!=string::npos || reason.find("DS content")!=string::npos?"wrong":"bad";
            }
#ifdef _WIN32
            // The next iteration rotates run0.log. The CRT stream still owns
            // a handle without FILE_SHARE_DELETE after the child exits.
            if (!_wfreopen(L"NUL", L"wb", stderr))
                throw runtime_error("Cannot release the session log.");
#endif
            resume=false;
            break;
        }
        unsetenv("BIANCA_RESULT");
        if (status == 87 && resume) put("BIANCA_SAVE_WARNING", "unreadable");
        else if (status != 86) return status;
        else unsetenv("BIANCA_SAVE_WARNING");
        if (resume) {
            args.resize(args.size()-2);
            resume = false;
        }
    }
    }
} catch (const InvalidCartridge &e) {
    cout << "wrong-input dlc1 " << e.what() << endl;
    return 2;
} catch (const invalid_argument &e) {
    cout << "wrong-input game " << e.what() << endl;
    if (argc == 1) setupui::warn(e.what());
    return 2;
} catch (const exception &e) {
    cerr << e.what() << endl;
    if (argc == 1) setupui::warn(e.what());
    return 3;
}
