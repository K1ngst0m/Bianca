// Included by player.cpp. All code generation happens under the player's cache.
#include <algorithm>
#include <cstring>
#include <thread>

string readText(const Path &path) {
    ifstream f(path, ios::binary);
    if (!f)
        throw runtime_error("Missing file: " + path.string());
    return {istreambuf_iterator<char>(f), {}};
}
void writeText(const Path &path, const string &text) {
    ofstream file;
    file.exceptions(ios::failbit | ios::badbit);
    file.open(path, ios::binary);
    file << text;
    file.close();
}

void extract(const Edition &ed, const Path &iso, const Path &out) {
    ifstream in(iso, ios::binary);
    string elf(2639920, 0);
    if (!in.seekg(ed.sector * 2048ULL).read(elf.data(), elf.size()))
        throw runtime_error("Cannot read boot file");
    writeText(out / "boot.elf", elf);
    // Follow the two LUI/ADDIU pairs in the constructor loop as in tools/build.py.
    auto word = [&](unsigned at) {
        unsigned v;
        if (at > elf.size() - 4)
            throw runtime_error("Invalid program address");
        memcpy(&v, elf.data() + at, 4);
        return v;
    };
    unsigned ph = word(28), offset = word(ph + 4), base = word(ph + 8);
    auto address = [&](unsigned pos) { return (word(pos) << 16) + int16_t(word(pos + 16)); };
    unsigned start = address(offset + 0x270), end = address(offset + 0x274);
    if (start < base || end <= start || end - start > 4096 || (end - start) % 4)
        throw runtime_error("Unexpected constructor list");
    ostringstream entries;
    for (unsigned a = start; a < end; a += 4)
        entries << hex << word(a - base + offset) << '\n';
    writeText(out / "entries.txt", entries.str());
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
    fs::create_directories(out / "vu0");
    fs::create_directories(out / "vu1");
    extract(ed, iso, out);
    cout << "progress 0.20 Translating game code" << endl;
    if (run({tools / eeName, out / "boot.elf", "--out", gen, "--entries", out / "entries.txt"}))
        throw runtime_error("EE translation failed");
    // All verified discs have the same post-victory join point.
    const Path rewards = gen / "unit_0027.cpp";
    string battle = readText(rewards);
    battle.erase(remove(battle.begin(), battle.end(), '\r'), battle.end());
    const string label = "L_0051F7D8:\n", header = "#include \"units.hpp\"\n";
    const auto pos = battle.find(label);
    if (!battle.starts_with(header) || pos == string::npos || battle.find(label, pos + 1) != string::npos)
        throw runtime_error("Victory reward binding mismatch");
    battle.insert(pos + label.size(), "    dq5_victory_rewards(c.r[18].w[0]);\n");
    battle.insert(header.size(), "#include \"rewards.hpp\"\n");
    writeText(rewards, battle);
    fs::copy_file(tools / "rewards.hpp", gen / "rewards.hpp");
    // Match tools/projection.py. Leave scripted decisions and all eligibility
    // checks untouched. Use the original random draw at each of these sites.
    auto bindUnit = [&](const char *filename, const string &declaration,
                         const vector<pair<string, string>> &bindings) {
        const auto path = gen / filename;
        string text = readText(path);
        text.erase(remove(text.begin(), text.end(), '\r'), text.end());
        for (const auto &[mark, replacement] : bindings) {
            const auto at = text.find(mark);
            if (at == string::npos || text.find(mark, at + 1) != string::npos)
                throw runtime_error("Game binding mismatch");
            text.replace(at, mark.size(), replacement);
        }
        writeText(path, declaration + "\n" + text);
    };
    bindUnit("unit_006C.cpp", "extern \"C\" void dq5_prompt(unsigned,unsigned);",
              {{"L_00630080:", R"(L_00630080:
    if (c.r[19].w[0] == 0x81a2 || c.r[19].w[0] == 0x817e || c.r[19].w[0] == 0x81a0 ||
        c.r[19].w[0] == 0x819b || c.r[19].w[0] == 0x826b || c.r[19].w[0] == 0x8271 ||
        c.r[19].w[0] == 'L' || c.r[19].w[0] == 'R' || c.r[19].w[0] == 'o' || c.r[19].w[0] == 0x828f)
        dq5_prompt(c.r[19].w[0], c.r[21].w[0]);)"}});
    bindUnit("unit_0022.cpp", "extern \"C\" bool dq5_encounter(bool,unsigned,unsigned,unsigned);",
              {{"if (t) { goto L_0050A310;",
                "if (dq5_encounter(t, c.f[1], c.f[0], c.lo.w[0])) { goto L_0050A310;"}});
    const string drop = "    c.r[2].d[0] = dq5_reward_roll(1, c.r[2].w[0], c.lo.w[0], c.r[17].w[0]);\n";
    const string join = "    c.r[3].d[0] = dq5_reward_roll(2, c.r[3].w[0], c.lo.w[0], c.r[18].w[0]);\n";
    bindUnit("unit_0024.cpp", "extern \"C\" unsigned dq5_reward_roll(unsigned,unsigned,unsigned,unsigned);",
              {{"L_005119B8:\n", "L_005119B8:\n" + drop}, {"L_00511AB8:\n", "L_00511AB8:\n" + drop},
               {"L_00511CCC:\n", "L_00511CCC:\n" + join}});
    // Keep the binding identical to tools/projection.py. The two list
    // builders initialize the page and cursor after the final row (42).
    auto books = [&](const char *unit, const char *entry, const char *a, const char *b, bool list) {
        Path path = gen / unit;
        string text = readText(path);
        text.erase(remove(text.begin(), text.end(), '\r'), text.end());
        for (auto pc : {entry, a, b}) {
            if (!pc) continue;
            string mark = string("L_00") + pc + ":\n";
            auto pos = text.find(mark);
            if (pos == string::npos || text.find(mark, pos+1) != string::npos)
                throw runtime_error("Adventure log binding mismatch");
            string prefix = list && pc != entry ? "if (c.r[17].w[0] == 41) " : "";
            text.insert(pos + mark.size(), "    " + prefix + "dq5_books(0x" + pc +
                        ", c.r[" + (pc == entry ? "4" : "16") + "].w[0]);\n");
        }
        writeText(path, "extern \"C\" void dq5_books(unsigned,unsigned);\n" + text);
    };
    books("unit_0071.cpp", "644010", "644470", "644DB0", true);
    books("unit_0072.cpp", "648220", "6482B8", nullptr, false);
    auto tactics = [&](const char *unit, std::initializer_list<const char *> sites, const string &action) {
        Path path = gen / unit;
        string text = readText(path);
        text.erase(remove(text.begin(), text.end(), '\r'), text.end());
        for (auto pc : sites) {
            string mark = string("L_00") + pc + ":\n";
            auto pos = text.find(mark);
            if (pos == string::npos || text.find(mark, pos+1) != string::npos)
                throw runtime_error("Field command binding mismatch");
            string call = string("dq5_tactics(0x") + pc + ")";
            text.insert(pos + mark.size(), "    " + (string(pc) == "4E11B0" ? call + ";" : "if (" + call + ") " + action) + "\n");
        }
        writeText(path, "extern \"C\" bool dq5_tactics(unsigned);\n" + text);
    };
    tactics("unit_0017.cpp", {"4DD4EC", "4DD638"}, "c.r[2].d[0] = 1;");
    tactics("unit_0018.cpp", {"4E10D4", "4E11B0"}, "{ c.r[17].d[0] = 6; c.r[2].d[0] = 1; }");
    tactics("unit_0019.cpp", {"4E69C8", "4E6A04"}, "goto L_004E6C48;");
    const Path unit = gen / "unit_0085.cpp";
    auto code = readText(unit);
#ifdef _WIN32
    code.erase(remove(code.begin(), code.end(), '\r'), code.end());
#endif
    const string match = "L_00694398:\n    c.f[0] = ld32((c.r[16].w[0] + 352u));";
    auto at = code.find(match);
    if (at == string::npos)
        throw runtime_error("Projection binding mismatch");
    code.insert(at + match.size(), "\n    c.f[0] = dq5_projection(c.r[16].w[0], c.f[0]);");
    writeText(unit, "extern \"C\" unsigned dq5_projection(unsigned, unsigned);\n" + code);
    if (run({tools / vuName, out / "vu1", gen, "--vu0-dir", out / "vu0", "--elf", out / "boot.elf"}))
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
