#pragma once
#include <optional>

// Standalone setup only. RecompLauncher owns its own file selection UI.
namespace setupui {
enum Input { disc, cartridge, art };
#ifdef _WIN32
inline Path pick(Input type) {
    wchar_t file[32768]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.lpstrTitle = type == disc ? L"Bianca - Select your Dragon Quest V PS2 disc" :
                        type == cartridge ? L"Bianca - Select your Dragon Quest V DS game (Cancel to skip)" :
                        L"Bianca - Choose either GLB from the matching art folder";
    dialog.lpstrFilter = type == disc ? L"PS2 disc (*.iso, *.chd)\0*.iso;*.chd\0All files\0*.*\0" :
                         type == cartridge ? L"DS game (*.nds, *.7z)\0*.nds;*.7z\0All files\0*.*\0" :
                         L"Companion art (*.glb)\0*.glb\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = 32768;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&dialog))
        return file;
    if (CommDlgExtendedError())
        throw runtime_error("Cannot open file picker.");
    return {};
}
inline bool question(const string &body) {
    return MessageBoxA(nullptr, body.c_str(), "Bianca", MB_ICONQUESTION | MB_YESNO) == IDYES;
}
inline void info(const string &body) {
    MessageBoxA(nullptr, body.c_str(), "Bianca", MB_ICONINFORMATION);
}
inline void warn(const string &body) {
    MessageBoxA(nullptr, body.c_str(), "Bianca", MB_ICONWARNING);
}
#else
inline bool available() {
    return !env("DISPLAY").empty() || !env("WAYLAND_DISPLAY").empty();
}
// The selected filename is data, never a command. A cancelled desktop dialog
// is final. Only try the packaged browser if the helper is absent or failed.
inline optional<string> runDialog(vector<string> args, bool &failed) {
    int fds[2];
    if (pipe2(fds, O_CLOEXEC))
        throw runtime_error("Cannot open file picker.");
    pid_t child = fork();
    if (!child) {
        close(fds[0]);
        dup2(fds[1], STDOUT_FILENO);
        close(fds[1]);
        unsetenv("LD_LIBRARY_PATH");
        vector<char *> raw;
        for (string &arg : args)
            raw.push_back(arg.data());
        raw.push_back(nullptr);
        execv(raw.front(), raw.data());
        _exit(127);
    }
    close(fds[1]);
    string value;
    char buffer[4096];
    for (;;) {
        auto n = read(fds[0], buffer, sizeof(buffer));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        if (value.size() < 32768)
            value.append(buffer, size_t(n));
    }
    close(fds[0]);
    int status{};
    if (child < 0)
        throw runtime_error("Cannot start file picker.");
    while (waitpid(child, &status, 0) < 0)
        if (errno != EINTR)
            throw runtime_error("File picker interrupted.");
    failed = !WIFEXITED(status) || WEXITSTATUS(status) > 1;
    if (failed || WEXITSTATUS(status))
        return {};
    if (!value.empty() && value.back() == '\n')
        value.pop_back();
    return value;
}
inline optional<string> dialog(vector<string> kde, vector<string> gtk, string action, string body) {
    if (!available()) return {};
    bool failed = false;
    for (auto *args : {&kde, &gtk}) {
        if (access(args->front().c_str(), X_OK)) continue;
        auto value = runDialog(std::move(*args), failed);
        if (!failed) return value;
    }
    auto picker = fs::canonical("/proc/self/exe").parent_path() / "libexec" / "picker";
    auto value = runDialog({picker.string(), action, body}, failed);
    if (failed && action != "warn" && action != "info")
        throw runtime_error("Cannot open setup. Use --prepare --game=DISC [--ds=FILE] from a terminal.");
    return value;
}
inline Path pick(Input type) {
    if (!available())
        throw runtime_error("Open Bianca on a desktop or use --prepare --game=DISC [--ds=FILE].");
    string title = type == disc ? "Select your Dragon Quest V PS2 disc" :
                   type == cartridge ? "Select your Dragon Quest V DS game (Cancel to skip)" :
                                       "Select either GLB from your art folder";
    string glob = type == disc ? "*.iso *.ISO *.chd *.CHD" :
                  type == cartridge ? "*.nds *.NDS *.7z *.7Z" : "*.glb";
    return dialog({"/usr/bin/kdialog", "--title", title, "--getopenfilename", env("HOME"), glob},
                  {"/usr/bin/zenity", "--file-selection", "--title=" + title,
                   "--file-filter=" + glob, "--file-filter=All files | *"},
                  type == disc ? "disc" : type == cartridge ? "cartridge" : "art", title).value_or("");
}
inline bool question(const string &body) {
    return dialog({"/usr/bin/kdialog", "--title", "Bianca", "--yesno", body},
                  {"/usr/bin/zenity", "--question", "--title=Bianca", "--no-markup", "--text=" + body}, "question", body).has_value();
}
inline void info(const string &body) {
    dialog({"/usr/bin/kdialog", "--title", "Bianca", "--msgbox", body},
           {"/usr/bin/zenity", "--info", "--title=Bianca", "--no-markup", "--text=" + body}, "info", body);
}
inline void warn(const string &body) {
    if (available())
        dialog({"/usr/bin/kdialog", "--title", "Bianca", "--error", body},
               {"/usr/bin/zenity", "--error", "--title=Bianca", "--no-markup", "--text=" + body}, "warn", body);
}
#endif

inline Path offer() {
    if (question("Add optional DS content?\n\nChoose your Japanese, US or Korean DS game. Bianca reads it locally and "
                 "downloads two verified art files from Bianca-Assets. You can also add it later."))
        return pick(cartridge);
    return {};
}
} // namespace setupui
