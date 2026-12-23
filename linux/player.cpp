// Portable player entry. No shell dispatch or network access.
#include <sys/stat.h>
#include "rates.hpp"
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
    string lang, name, hash;
    unsigned sector;
    uintmax_t bytes;
};
const Edition editions[] = {
    {"ja", "Japanese", "d878416ff6f135de5ea98ef08f2b28e94f5705c75b86d2e1f360a2c86d1864a1", 524941, 2549121024},
    {"zh", "Chinese", "9eeebaf246322b7c2fa0d4e3999a355f67bb97a85d8f83df43286066f7b3217c", 293, 2558394368},
    {"en", "English", "e51796e3677f6b5b96a9f3c90159d8cc2cc54d0dc607ac1ce314bffc32d2ce02", 524941, 2654199808},
    {"ar", "Arabic", "3a73c85b79d038f6948ad09d5e8939246d9e9c3f132eab134bf9aef4abf9d55d", 524941, 3931742208ULL},
};
const Edition &identify(const string &hash) {
    for (const auto &ed : editions)
        if (hash == ed.hash)
            return ed;
    throw invalid_argument("Unknown logical disc SHA-256. Use Japan, Chinese patch, English v1.2 DQ or Arabic patch.");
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
#include "mods.hpp"
#include "languages.hpp"
#include <cmath>

#ifdef _WIN32
int wmain(int argc, wchar_t **argsW) try {
    vector<string> argv;
    for (int i = 0; i < argc; ++i) argv.push_back(utf8(argsW[i]));
    Path root = programRoot(), input, data;
    bool interactive = argc == 1 && env("RECOMPLAUNCHER_DATA").empty();
#else
int main(int argc, char **argv) try {
    umask(0077);
    Path root = fs::canonical("/proc/self/exe").parent_path(), input, data;
#endif
    string frequency[3]{"1", "1", "1"};
    string expRate = "1", goldRate = "1", speed = "1";
    bool setup = false, boosted = false, listLanguages = false;
    string language;
    vector<string> options;
    for (int i = 1; i < argc; ++i) {
        string arg(argv[i]);
        auto rate = std::find(std::begin(rates::flags), std::end(rates::flags), arg);
        if (rate != std::end(rates::flags)) {
            if (++i >= argc || rates::parse(argv[i]) == rates::choices.size())
                throw runtime_error(arg + " needs 0, 0.25, 0.5, 1, 2, 4, 8, 16 or max");
            frequency[rate - std::begin(rates::flags)] = argv[i];
            boosted = true;
            continue;
        }
        if (arg == "--exp" || arg == "--gold" || arg == "--game-speed") {
            if (++i >= argc || string(argv[i]).size() != 1 || argv[i][0] < '1' || argv[i][0] > '8')
                throw runtime_error(arg + " needs a whole number from 1 to 8");
            (arg == "--exp" ? expRate : arg == "--gold" ? goldRate : speed) = argv[i];
            boosted = true;
            continue;
        }
        if (arg == "--list-languages")
            listLanguages = true;
        else if (arg == "--language" || arg.starts_with("--language=")) {
            if (!language.empty() || (arg == "--language" && i + 1 == argc))
                throw runtime_error("Specify --language ja, zh, en or ar once.");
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
                    "dq5 --language ja|zh|en|ar|x-ID [--kana] (remember language for next launch)\n"
                    "dq5 --language TARGET --import-card-from SOURCE (experimental, empty target only)\n"
                    "dq5 --prepare [--game=DISC] [--data=DIR] (omit DISC to reuse your copy)\n"
                    "dq5 [--data=DIR] [--mode native|hd|240p|240i] [--crt] [--wide|--compat] [--ui-layout wide|compat] "
                    "[--fps 60|30] [--fullscreen] [--r3-speed]\n"
                 << "    [--encounter-rate N] [--drop-rate N] [--recruit-rate N]  N = 0|0.25|0.5|1|2|4|8|16|max\n"
                 << "    [--exp 1..8] [--gold 1..8] [--game-speed 1..8]\n"
                 << "    [--crt-preset hyllian|zfast-crt|crt-beans-fast-rgb|crt-beans-rgb|crt-guest-advanced]\n"
                 << "    [--models | --model SLUG] [--mods | --mod DIR] [--keys FILE] [--crt-template FILE] [--scan 0..1] [--mask 0..1]\n"
                 << "    [--resume [--keep-current-card]] [--list-backups | --restore-card SHA256]\n";
            return 0;
        } else
            options.push_back(arg);
    }
    if (!setup && !input.empty())
        throw invalid_argument("Use --prepare --game=DISC to change edition.");
    if (listLanguages && (!language.empty() || boosted || setup || !options.empty()))
        throw runtime_error("Use --list-languages on its own or with --data.");
    if (setup && (boosted || !options.empty() || !language.empty()))
        throw runtime_error("Only --game and --data are supported during setup.");
    if (!env("RECOMPLAUNCHER_DATA").empty())
        data = fromText(env("RECOMPLAUNCHER_DATA"));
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
    data = fs::absolute(data);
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
#ifdef _WIN32
    if (interactive && (library.primary.empty() || !requestedImport.empty())) {
        if (!requestedImport.empty()) commitText(library.choice(), remembered);
        input = pickDisc();
        if (input.empty()) return 0;
        setup = true;
    }
    if (interactive && !fs::is_regular_file(complete)) setup = true;
#endif
    if (setup) {
        if (library.primary.empty() && input.empty())
            throw invalid_argument("Select a PS2 ISO or CHD first.");
        fs::remove(complete);
        string added;
        if (!input.empty()) added = library.install(input, requestedImport);
        for (const auto &ed : editions) {
            if (added == ed.lang) continue;
            const auto copy = library.slot(ed) / "disc.iso";
            if (!fs::is_regular_file(copy) && library.primary != ed.lang) continue;
            if (!library.ready(ed, true) || (input.empty() && ed.lang == library.primary))
                library.install(copy, ed.lang);
        }
        if (!added.empty()) remembered = added;
        if (remembered.empty()) remembered = library.primary;
        if (!packs.contains(remembered) && !library.ready(byLanguage(remembered))) remembered = library.primary;
        commitText(library.choice(), remembered);
        commitText(complete, library.primary);
#ifdef _WIN32
        if (!interactive)
#endif
            return 0;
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
    string mode = "native", crtPreset, layout, fps;
    const vector<string> filters{"hyllian", "zfast-crt", "crt-beans-fast-rgb", "crt-beans-rgb", "crt-guest-advanced"};
    bool wide = true, crt = false, full = false, r3 = false, listing = false, resume = false, keep = false;
    bool kana = false;
    string importFrom, restore, scan = "0.72", mask = "0.5";
    Path keys, custom, mod;
    string model;
    auto strength = [](const string &arg) {
        size_t n = 0;
        double val = stod(arg, &n);
        if (n != arg.size() || !isfinite(val) || val < 0 || val > 1)
            throw runtime_error("Expected a strength from 0 to 1");
        return to_string(val);
    };
    for (size_t i = 0; i < options.size(); ++i) {
        const auto &arg = options[i];
        if (arg == "--mode" && i + 1 < options.size())
            mode = options[++i];
        else if (arg == "--wide")
            wide = true;
        else if (arg == "--compat")
            wide = false;
        else if (arg == "--fps") {
            if (!fps.empty() || i+1 == options.size())
                throw invalid_argument("Choose one render rate, 60 or 30.");
            fps = options[++i];
            if (fps != "60" && fps != "30")
                throw invalid_argument("Render rate must be 60 or 30.");
        } else if (arg == "--ui-layout") {
            if (!layout.empty() || i + 1 >= options.size())
                throw invalid_argument("Choose one UI layout: wide or compat.");
            layout = options[++i];
            if (layout != "wide" && layout != "compat")
                throw invalid_argument("UI layout must be wide or compat.");
        } else if (arg == "--crt")
            crt = true;
        else if (arg == "--crt-preset" && i + 1 < options.size()) {
            crtPreset = options[++i];
            for (auto &ch : crtPreset) ch = char(std::tolower(static_cast<unsigned char>(ch)));
            if (crtPreset.empty()) throw runtime_error("Missing CRT preset");
            crt = true;
        } else if (arg == "--fullscreen")
            full = true;
        else if (arg == "--r3-speed")
            r3 = true;
        else if (arg == "--keys" && i + 1 < options.size())
            keys = fromText(options[++i]);
        else if (arg == "--crt-template" && i + 1 < options.size())
            custom = fromText(options[++i]);
        else if (arg == "--scan" && i + 1 < options.size())
            scan = strength(options[++i]);
        else if (arg == "--mask" && i + 1 < options.size())
            mask = strength(options[++i]);
        else if (arg == "--kana")
            kana = true;
        else if (arg == "--import-card-from" && i + 1 < options.size())
            importFrom = byLanguage(options[++i]).lang;
        else if (arg == "--list-backups")
            listing = true;
        else if (arg == "--restore-card" && i + 1 < options.size())
            restore = options[++i];
        else if (arg == "--resume")
            resume = true;
        else if (arg == "--keep-current-card")
            keep = true;
        else if (arg == "--models" || arg == "--model") {
            if (!model.empty() || (arg == "--model" && i+1 == options.size()))
                throw runtime_error("Choose --models or one --model SLUG.");
            model = arg == "--models" ? "active" : options[++i];
            if (model.empty() || model.size() > 32 ||
                model.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != string::npos)
                throw runtime_error("Model names must use 1-32 lowercase letters, digits or hyphens.");
        } else if (arg == "--mods") {
            mod = data / "mods" / ed.lang;
            // A v002 installation's unqualified DATA belongs only to the original disc.
            if (ed.lang == library.primary && !fs::exists(mod / "DATA") && fs::exists(data / "mods/DATA"))
                mod = data / "mods";
        }
        else if (arg == "--mod" && i + 1 < options.size())
            mod = fromText(options[++i]);
        else
            throw runtime_error("Unknown argument " + arg);
    }
    size_t preset = 0;
    if (!crtPreset.empty()) {
        if (!custom.empty()) throw runtime_error("Use either --crt-preset or --crt-template");
        while (preset < filters.size() && filters[preset] != crtPreset) ++preset;
        if (preset == filters.size()) throw runtime_error("Unknown CRT preset. See --help.");
    }
    if (mode != "native" && mode != "hd" && mode != "240p" && mode != "240i")
        throw runtime_error("Invalid mode");
    if (listing && !restore.empty())
        throw runtime_error("List and restore are separate operations.");
    if (keep && !resume)
        throw runtime_error("--keep-current-card requires --resume");
    if (resume && (listing || !restore.empty()))
        throw runtime_error("Card management runs separately from the game.");
    Path save = data / "saves" / ed.lang, profile = cache / ed.lang / library.build;
    if (!importFrom.empty() && (!pinned || pack || options.size() != 2 || boosted || importFrom == language ||
                                !library.ready(byLanguage(importFrom))))
        throw runtime_error("Use --language TARGET --import-card-from SOURCE with two installed editions only.");
    if (pack && !mod.empty()) throw runtime_error("Turn off Mods before using a language pack.");
    if (pack) {
        mod = data / "languages" / language;
        save = save / "packs" / language;
        profile = profile / "packs" / language;
    }
    if (kana && ed.lang == "en") {
        if (!mod.empty()) throw runtime_error("Turn off Mods and language packs or disable --kana.");
        withKana(disc, library);
        profile /= "kana";
    }
    if (!mod.empty()) {
        string id = modImage(disc, ed, mod, cache / "mods", pack);
        save = pack ? save / id : save / "mods" / id;
        profile = pack ? profile / id : profile / "mods" / id;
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
    if (!importFrom.empty()) {
        importCard(data / "saves" / importFrom / "card.ps2", card);
        return 0;
    }
    // A deletion can follow several saves in one session. Index its exact
    // pre-delete image by digest alongside the ordinary startup backups.
    auto pending = save / "before-delete";
    if (!fs::is_symlink(pending) && fs::is_directory(pending)) {
        for (const auto &file : fs::directory_iterator(pending)) {
            if (file.is_symlink() || !file.is_regular_file() || file.path().extension() != ".ps2" ||
                file.file_size() != 0x840000 || fs::hard_link_count(file.path()) != 1) continue;
            fs::create_directories(backups);
            auto sum = hashFile(file.path());
            auto dest = backups / (sum + ".ps2");
            if (fs::is_symlink(dest)) continue;
            if (!fs::exists(dest)) fs::rename(file.path(), dest);
            else if (fs::is_regular_file(dest) && hashFile(dest) == sum) fs::remove(file.path());
        }
    }
    if (listing) {
        cout << "Profile " << save << endl;
        vector<pair<time_t, string>> copies;
        if (fs::is_directory(backups))
            for (auto &file : fs::directory_iterator(backups))
                if (!file.is_symlink() && file.is_regular_file() && file.path().extension() == ".ps2" &&
                    file.file_size() == 0x840000 && hashFile(file.path()) == file.path().stem().string()) {
#ifdef _WIN32
                    struct _stat64 info {};
                    if (_wstat64(file.path().c_str(), &info) == 0)
#else
                    struct stat info {};
                    if (stat(file.path().c_str(), &info) == 0)
#endif
                        copies.emplace_back(info.st_mtime, file.path().stem().string());
                }
        sort(copies.rbegin(), copies.rend());
        for (auto &[when, sum] : copies)
            cout << "verified " << sum << "  " << put_time(gmtime(&when), "%F %T UTC") << endl;
        if (copies.empty())
            cout << "No verified backups for this card." << endl;
        return 0;
    }
    if (!restore.empty() &&
        (restore.size() != 64 || restore.find_first_not_of("0123456789abcdef") != string::npos))
        throw runtime_error("Supply the full verified SHA-256 from --list-backups");
    if (fs::exists(card)) {
        if (!fs::is_regular_file(card) || fs::file_size(card) != 0x840000 || fs::hard_link_count(card) != 1) {
            cerr << "Unexpected card file, preserving it." << endl;
            return 4;
        }
        string sha = hashFile(card);
        auto copy = backups / (sha + ".ps2");
        if (fs::is_symlink(backups) || fs::is_symlink(copy))
            return 4;
        fs::create_directories(backups);
        if (!fs::exists(copy)) {
            fs::remove(backups / "card.tmp");
            fs::copy_file(card, backups / "card.tmp");
            if (hashFile(backups / "card.tmp") != sha)
                return 4;
            fs::rename(backups / "card.tmp", copy);
        }
        if (hashFile(copy) != sha)
            return 4;
    }
    if (!restore.empty()) {
        auto from = backups / (restore + ".ps2"), tmp = save / "restore.tmp";
        if (fs::is_symlink(from) || !fs::is_regular_file(from) || fs::file_size(from) != 0x840000 ||
            hashFile(from) != restore)
            throw runtime_error("Card backup absent or damaged");
        fs::remove(tmp);
        fs::copy_file(from, tmp);
        if (hashFile(tmp) != restore)
            return 4;
        fs::rename(tmp, card);
        cout << "Card restored " << restore << endl;
        return 0;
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
    // The upstream card test deliberately modifies a page. It must never
    // be inherited from a development session by a player's process.
    unsetenv("PS2_TEST_CARD_DIRTY");
    // Cosmetic packs never redirect the disc, card or snapshot directory.
    unsetenv("BIANCA_MODEL");
    if (!model.empty())
        put("BIANCA_MODEL", data / "mods" / "models" / (model + ".bmodel"));
    put("PS2_KEYS", keys);
    put("DQ5_CARD_GUARD", "1");
    Path newest;
    if (resume) {
        const auto states = profile / "states";
        if (fs::is_symlink(states))
            throw runtime_error("Refusing a linked snapshot directory.");
        // Match F8's filename tie-break and pass the exact file checked below.
        if (fs::is_directory(states)) {
            fs::file_time_type latest{};
            for (const auto &p : fs::directory_iterator(states)) {
                const auto name = p.path().filename().string();
                if (name.size() <= 12 || !name.starts_with("quick_") || !name.ends_with(".state") ||
                    p.is_symlink() || !p.is_regular_file())
                    continue;
                const auto time = p.last_write_time();
                if (newest.empty() || time > latest || (time == latest && p.path() > newest)) {
                    latest = time;
                    newest = p.path();
                }
            }
        }
        if (newest.empty())
            throw runtime_error("No quick save for this edition and build.");
        Path copy = newest;
        copy += ".ps2";
        if (!keep && (fs::is_symlink(copy) || !fs::is_regular_file(card) || !fs::is_regular_file(copy) ||
                      hashFile(card) != hashFile(copy))) {
            cerr << "Card differs or cannot be verified. Resume cancelled. Use --resume --keep-current-card to "
                    "continue."
                 << endl;
            return 4;
        }
    }
#ifdef _WIN32
    put("PS2_VU_CXX", root / "libexec/bin/clang++.exe");
#else
    put("PS2_VU_CXX", root / "libexec/cxx");
#endif
    put("PS2_EE_LIVE", profile / "ee");
    put("PS2_VU_LIVE", profile / "vu");
    put("PS2_SPU2_KON_LATE", "1");
    put("PS2_WINDOW_TITLE", "Dragon Quest V [" + language + "]");
    put("DQ5_FPS", fps.empty() ? "60" : fps);
    put("DQ5_EXP_MULTIPLIER", expRate);
    put("DQ5_GOLD_MULTIPLIER", goldRate);
    put("DQ5_GAME_SPEED", speed);
    for (unsigned i = 0; i < std::size(frequency); ++i) put(rates::variables[i], frequency[i]);
    put("DQ5_BATTLE_SPEED", "1");
    put("DQ5_R3_SPEED", r3 ? "1" : "0");
    if (layout.empty()) unsetenv("DQ5_UI_LAYOUT");
    else put("DQ5_UI_LAYOUT", layout);
    put("DQ5_EXPERIMENTAL_WIDE", "1");
    if (wide) unsetenv("DQ5_COMPAT");
    else put("DQ5_COMPAT", "1");
    if (mode != "native")
        put("PS2_SCALE", mode == "hd" ? "2" : "1");
    const bool retro = mode.starts_with("240");
    if (mode == "240i")
        put("PS2_PRESENT_SKIP", "0");
    auto shader = [&](bool filter) {
        auto text = readText(custom.empty() ? root / "display.wgsl" : custom);
        auto replace = [&](string key, string value) {
            auto at = text.find(key);
            if (at == string::npos)
                throw runtime_error("Incomplete display template");
            text.replace(at, key.size(), value);
        };
        replace("@CRT@", filter ? "true" : "false");
        replace("@RETRO@", retro ? "true" : "false");
        replace("@FIELDS@", mode == "240i" ? "true" : "false");
        replace("@SCAN@", scan);
        replace("@MASK@", mask);
        auto target = profile / (filter ? "crt.wgsl" : "display.wgsl");
        writeText(target, text);
        return target;
    };
    if (!custom.empty())
        put("PS2_BLIT_SHADER", shader(false));
    put("DQ5_CRT_SHADER", shader(true));
    put("DQ5_CRT_ON", crt ? "1" : "0");
    put("DQ5_CRT_CUSTOM", custom.empty() ? "0" : "1");
    put("DQ5_FIELDS", mode == "240i" ? "1" : "0");
    put("DQ5_RETRO", retro ? "1" : "0");
    put("DQ5_CRT_PRESET", to_string(preset));
    if (custom.empty()) put("DQ5_CRT_DIR", root / "crt");
    else unsetenv("DQ5_CRT_DIR");
    const bool launcher = !env("RECOMPLAUNCHER_DATA").empty();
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
        put("BIANCA_FONT_DISC", library.slot(ed) / "disc.iso");
        put("BIANCA_FONT_LANGUAGE", language);
    }
    put("DQ5_PC_MENU", "1");
    put("BIANCA_COMMAND_FONT", root / "fonts.bft");
    put("DQ5_LANGUAGE", language);
    put("DQ5_LANGUAGES", menu);
    put("DQ5_LANGUAGE_FILE", library.choice());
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
    cerr << "Play " << language << " mode=" << mode << " wide=" << wide << " crt=" << crt
         << " fullscreen=" << full << " r3_speed=" << r3 << endl;
#ifdef _WIN32
    vector<Path> args = {
#else
    vector<string> args = {
#endif
        player,        "--disc", disc,        "--game-dir", profile,
        "--quick-dir", profile,  "--memcard", card,         full ? "--fullscreen" : "--window"};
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
        if (status != 86) return status;
        if (resume) {
            args.resize(args.size()-2);
            resume = false;
        }
    }
} catch (const invalid_argument &e) {
    cout << "wrong-input game " << e.what() << endl;
#ifdef _WIN32
    if (argc == 1) MessageBoxA(nullptr, e.what(), "Bianca - Check disc", MB_ICONWARNING);
#endif
    return 2;
} catch (const exception &e) {
    cerr << e.what() << endl;
#ifdef _WIN32
    if (argc == 1) MessageBoxA(nullptr, e.what(), "Bianca - Setup or launch failed", MB_ICONERROR);
#endif
    return 3;
}
