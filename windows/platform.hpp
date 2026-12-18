// Windows player primitives. Paths stay wide across the process boundary.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <bcrypt.h>
#include <fcntl.h>
#include <io.h>

string utf8(const Path &p) {
    auto s = p.u8string();
    return {s.begin(), s.end()};
}
Path fromText(const string &s) { return u8string(s.begin(), s.end()); }
Path programRoot() {
    wstring buf(32768, 0);
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
    if (!n || n >= buf.size()) throw runtime_error("Cannot locate Bianca.");
    return Path(buf.substr(0, n)).parent_path();
}
string env(const char *key) {
    wstring buf(32768, 0);
    DWORD n = GetEnvironmentVariableW(Path(key).c_str(), buf.data(), DWORD(buf.size()));
    if (n >= buf.size()) throw runtime_error("Environment variable too long");
    return utf8(buf.substr(0, n));
}
void put(const char *key, const Path &value) {
    if (!SetEnvironmentVariableW(Path(key).c_str(), value.c_str()))
        throw runtime_error("Cannot configure environment");
}
void unsetenv(const char *key) { SetEnvironmentVariableW(Path(key).c_str(), nullptr); }

string hashFile(const Path &path) {
    ifstream in(path, ios::binary);
    if (!in) throw runtime_error("Cannot open " + utf8(path));
    in.exceptions(ios::badbit);
    BCRYPT_ALG_HANDLE provider{};
    if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0))
        throw runtime_error("SHA-256 unavailable");
    auto closeProvider = [](void *p) { BCryptCloseAlgorithmProvider(p, 0); };
    unique_ptr<void, decltype(closeProvider)> lifetime(provider, closeProvider);
    BCRYPT_HASH_HANDLE hash{};
    if (BCryptCreateHash(provider, &hash, nullptr, 0, nullptr, 0, 0))
        throw runtime_error("Cannot start SHA-256");
    unique_ptr<void, decltype(&BCryptDestroyHash)> guard(hash, BCryptDestroyHash);
    vector<unsigned char> block(1024 * 1024);
    while (in) {
        in.read(reinterpret_cast<char *>(block.data()), block.size());
        if (in.gcount() && BCryptHashData(hash, block.data(), ULONG(in.gcount()), 0))
            throw runtime_error("Cannot hash input");
    }
    unsigned char result[32];
    if (BCryptFinishHash(hash, result, sizeof result, 0)) throw runtime_error("SHA-256 failed");
    ostringstream text;
    for (unsigned byte : result) text << hex << setfill('0') << setw(2) << byte;
    return text.str();
}

// Keep handles until exit. The running game inherits the locks if the parent is closed.
HANDLE ownFile(const Path &file) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, &sa, OPEN_ALWAYS,
                           FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    return h;
}
void setLog(const Path &file) {
    if (fs::is_symlink(file)) throw runtime_error("Refusing a linked log");
    if (!_wfreopen(file.c_str(), L"wb", stderr)) throw runtime_error("Cannot write game log");
    auto h = reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stderr)));
    if (!SetHandleInformation(h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT) || !SetStdHandle(STD_ERROR_HANDLE, h))
        throw runtime_error("Cannot redirect game log");
}

// All arguments here are paths or fixed switches. Quotes cannot be part of a file name.
HANDLE startProcess(const vector<Path> &args) {
    wstring cmd;
    for (const auto &arg : args) {
        const auto &s = arg.native();
        if (s.find(L'"') != wstring::npos) throw invalid_argument("Unexpected quote in path");
        if (!cmd.empty()) cmd += L' ';
        cmd += L'"' + s;
        for (auto i = s.rbegin(); i != s.rend() && *i == L'\\'; ++i) cmd += L'\\';
        cmd += L'"';
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(args[0].c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &startup, &child))
        throw runtime_error("Cannot start " + utf8(args[0]) + " (" + to_string(GetLastError()) + ")");
    CloseHandle(child.hThread);
    return child.hProcess;
}
int finish(HANDLE child) {
    DWORD status = 1;
    if (WaitForSingleObject(child, INFINITE) == WAIT_OBJECT_0) GetExitCodeProcess(child, &status);
    CloseHandle(child);
    return int(status);
}
int run(const vector<Path> &args) { return finish(startProcess(args)); }
Path pickDisc() {
    wchar_t buf[32768]{};
    OPENFILENAMEW box{};
    box.lStructSize = sizeof(box);
    box.lpstrTitle = L"Bianca - Select your Dragon Quest V PS2 disc";
    box.lpstrFilter = L"PS2 disc (*.iso, *.chd)\0*.iso;*.chd\0All files\0*.*\0";
    box.lpstrFile = buf;
    box.nMaxFile = 32768;
    box.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&box)) return buf;
    if (CommDlgExtendedError()) throw runtime_error("Cannot open file picker");
    return {};
}
