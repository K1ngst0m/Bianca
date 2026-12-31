// Included by player.cpp. All code generation happens under the player's cache.
#include <algorithm>
#include <cstring>
#include <thread>

#include "bindings.hpp"
#include "vector_programs.hpp"
using preparation::readText;
using preparation::writeText;

void extract(const Edition &ed, const Path &iso, const Path &out) {
    ifstream in(iso, ios::binary);
    // The Korean patch appends a program segment after the section table.
    // Every other edition keeps the retail length.
    string elf(ed.lang == "ko" ? 2641568 : 2639920, 0);
    if (!in.seekg(ed.sector * 2048ULL).read(elf.data(), elf.size()))
        throw runtime_error("Cannot read boot file");
    writeText(out / "boot.elf", elf);
    if (hashFile(out / "boot.elf") != ed.elf)
        throw runtime_error("Unexpected boot program for verified edition");
    writeText(out / "entries.txt", preparation::translationEntries(elf, ed.lang));
    preparation::vectors::extract(elf, out / "vu1");
}

#ifdef _WIN32
#include "../windows/game.hpp"
constexpr auto unpackName = "libexec/chdunpack.exe";
constexpr auto eeName = "eerecomp.exe", vuName = "vurecomp.exe";
#else
constexpr auto unpackName = "libexec/chdunpack";
constexpr auto eeName = "eerecomp", vuName = "vurecomp";
#endif
void compileGame(const Edition &ed, const Path &iso, const Path &root, const Path &out) {
    const auto tools = root / "libexec", gen = out / "gen";
    fs::create_directories(gen);
    extract(ed, iso, out);
    preparation::textOverlays(ed.lang, iso, out / "overlays");
    cout << "progress 0.20 Translating game code" << endl;
    if (run({tools / eeName, out / "boot.elf", "--out", gen, "--entries", out / "entries.txt",
             "--overlays", out / "overlays"}))
        throw runtime_error("EE translation failed");
    preparation::bindGame(gen, tools / "rewards.hpp", ed.hash, ed.elf);
    if (run({tools / vuName, out / "vu1", gen, "--elf", out / "boot.elf"}) ||
        !fs::is_regular_file(gen / "vu1_table.cpp"))
        throw runtime_error("VU translation failed");

    vector<Path> src;
    for (auto &p : fs::directory_iterator(gen))
        if (p.path().extension() == ".cpp")
            src.push_back(p.path());
    sort(src.begin(), src.end());
    if (src.empty()) throw runtime_error("No translated units");
#ifdef _WIN32
    windowsGame(tools, out, gen, src);
#else
    vector<string> link = {tools / "cxx", "-o", out / "play", tools / "host.o"};
    size_t batch = clamp(thread::hardware_concurrency(), 1u, 8u);
    for (size_t i = 0; i < src.size(); i += batch) {
        cout << "progress " << .25 + .68 * i / src.size() << " Compiling " << i << "/" << src.size() << endl;
        vector<pid_t> pids;
        bool ok = true;
        for (size_t j = i; j < min(src.size(), i + batch); ++j) {
            string obj = src[j].string() + ".o";
            link.push_back(obj);
            auto pid = fork();
            if (!pid) {
                try {
                    execute({tools / "cxx", "-std=gnu++20", "-DPS2_GPU", "-DNDEBUG", "-O3", "-w", "-isystem",
                             tools / "include", "-I", gen, "-c", src[j], "-o", obj});
                } catch (...) {
                    _exit(127);
                }
            }
            if (pid < 0) {
                ok = false;
                break;
            }
            pids.push_back(pid);
        }
        for (auto pid : pids) {
            int status = 0;
            while (waitpid(pid, &status, 0) < 0)
                if (errno != EINTR)
                    throw runtime_error("Worker failed");
            if (!WIFEXITED(status) || WEXITSTATUS(status))
                ok = false;
        }
        if (!ok)
            throw runtime_error("Offline compiler failed");
    }
    cout << "progress 0.95 Linking native game" << endl;
    link.insert(link.end(), {tools / "libps2runtime.a", root / "usr/lib/libSDL2-2.0.so.0",
                             tools / "libwgpu_native.a", "-ldl", "-pthread", "-lm", "-s"});
    if (run(link))
        throw runtime_error("Native linking failed");
#endif
}
