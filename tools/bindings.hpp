#pragma once
// Shared by offline players and the development build. Operate exclusively
// on fresh temporary translation units after disc and ELF verification.
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace preparation {
using namespace std;
namespace fs = std::filesystem;
using Path = fs::path;

inline string readText(const Path &path) {
    ifstream f(path, ios::binary);
    if (!f)
        throw runtime_error("Missing file: " + path.string());
    return {istreambuf_iterator<char>(f), {}};
}
inline void writeText(const Path &path, const string &text) {
    ofstream file;
    file.exceptions(ios::failbit | ios::badbit);
    file.open(path, ios::binary);
    file << text;
    file.close();
}

inline string translationEntries(const string &elf, const string &language) {
    auto word = [&](uint64_t at) {
        uint32_t v;
        if (at > elf.size() || elf.size() - at < sizeof v)
            throw runtime_error("Invalid program address");
        memcpy(&v, elf.data() + at, sizeof v);
        return v;
    };
    const uint64_t ph = word(28), offset = word(ph + 4), base = word(ph + 8), size = word(ph + 16);
    if (word(ph) != 1 || word(24) != base + 8 || offset + size > elf.size() || size < 0x294)
        throw runtime_error("Invalid boot program layout");
    const auto address = [&](uint64_t pos, uint32_t reg) {
        const uint32_t high = word(pos), low = word(pos + 16);
        if ((high >> 16) != 0x3c00 + reg || (low >> 16) != 0x2400 + reg * 33)
            throw runtime_error("Unknown constructor table setup");
        return (high << 16) + int16_t(low);
    };
    const uint64_t start = address(offset + 0x270, 4), end = address(offset + 0x274, 5);
    if (start < base || end <= start || end > base + size || end - start > 4096 || (start | end) % 4)
        throw runtime_error("Unexpected constructor list");
    ostringstream entries;
    for (uint64_t a = start; a < end; a += 4) {
        const auto target = word(offset + a - base);
        if (target < base || target >= base + size || target % 4)
            throw runtime_error("Invalid constructor address");
        entries << hex << target << '\n';
    }
    // The translator discovers jumps from the main program into either
    // text module, but not jumps between the two modules. Include the
    // price formatter and both continuations as module-relative entries.
    if (language == "ar")
        entries << "b9e000_text:750\nbf9000_text:e1c\nbf9000_text:1830\n";
    return entries.str();
}

// The Arabic, Italian and Korean editions load additional code ranges with the
// text resources. Give the translator only those ranges, in a fresh build
// directory. It discovers calls and returns from the player's own files.
inline void textOverlays(const string &language, const Path &iso, const Path &dir) {
    if (!fs::create_directory(dir))
        throw runtime_error("Expected a fresh text overlay directory");
    if (language != "ar" && language != "it" && language != "ko")
        return;
    ifstream in(iso, ios::binary);
    // Arabic extends the font. Korean extends DATA/FONT/system.msd with its
    // syllable input method, compact glyph uploads and number formatting.
    const bool korean = language == "ko";
    auto extract = [&](unsigned base, size_t length) {
        const uint64_t resource = korean ? 0x8b402000ULL : language == "it" ? 0x4cffc000ULL : 0xd643a000ULL;
        const unsigned loadAddress = korean ? 0x00b20000 : 0x00b30000;
        string data(length, 0);
        if (!in.seekg(resource + base - loadAddress).read(data.data(), length))
            throw runtime_error("Cannot read translated text program");
        // The name and format buffers are addressed like functions. Their
        // initial bytes even decode as instructions. Letting the translator
        // follow either data pointer makes the entire text module fail its
        // code check as soon as the game writes a label. Stop analysis at
        // those two addresses in the private translation image only. The
        // disc and live memory (including restored snapshots) stay intact.
        if (base == 0x00bf9000) {
            constexpr unsigned nonCode = 0x48000000; // invalid EE opcode in the offline decoder
            for (unsigned buffer : {0x00bfc300u, 0x00bfc800u})
                memcpy(data.data() + (buffer - base), &nonCode, sizeof(nonCode));
        }
        ostringstream name;
        name << hex << base << "_text.bin";
        writeText(dir / name.str(), data);
    };
    if (language == "it") {
        // v1.3 stores the sabrecat name converters after the name tables.
        extract(0x00bf8600, 0x400);
        return;
    }
    if (korean) {
        extract(0x00b3a000, 0x5688);
        return;
    }
    extract(0x00b9e000, 0x2000);
    extract(0x00bf9000, 0x7000);
}

inline void bindGame(const Path &gen, const Path &rewardsHeader, const string &disc, const string &elf) {
    string language;
#define EDITION(lang, title, digest, program, sector, size) if (disc == digest && elf == program) language = lang;
#include "editions.inc"
#undef EDITION
    if (language.empty())
        throw runtime_error("Invalid disc and boot program pair");
    // Reject mixed or previously bound input before editing any units.
    vector<pair<Path, string>> pending;
    auto stage = [&](const Path &path, string code) { pending.emplace_back(path, std::move(code)); };
    auto fresh = [](const Path &path) {
        auto code = readText(path);
        code.erase(remove(code.begin(), code.end(), '\r'), code.end());
        if (!code.starts_with("#include \"units.hpp\"\n") || code.find("dq5_") != string::npos ||
            code.find("#include \"rewards.hpp\"") != string::npos)
            throw runtime_error("Expected an unbound unit: " + path.filename().string());
        return code;
    };
    // All verified discs have the same post-victory join point.
    const Path rewards = gen / "unit_0027.cpp";
    string battle = fresh(rewards);
    const string label = "L_0051F7D8:\n", header = "#include \"units.hpp\"\n";
    const auto pos = battle.find(label);
    if (!battle.starts_with(header) || pos == string::npos || battle.find(label, pos + 1) != string::npos)
        throw runtime_error("Victory reward binding mismatch");
    battle.insert(pos + label.size(), "    dq5_victory_rewards(c.r[18].w[0]);\n");
    battle.insert(header.size(), "#include \"rewards.hpp\"\n");
    stage(rewards, battle);
    // Leave scripted decisions and all eligibility
    // checks untouched. Use the original random draw at each of these sites.
    auto bindUnit = [&](const char *filename, const string &declaration,
                        const vector<pair<string, string>> &bindings) {
        const auto path = gen / filename;
        string text = fresh(path);
        for (const auto &[mark, replacement] : bindings) {
            const auto at = text.find(mark);
            if (at == string::npos || text.find(mark, at + 1) != string::npos)
                throw runtime_error("Game binding mismatch");
            text.replace(at, mark.size(), replacement);
        }
        stage(path, declaration + "\n" + text);
    };
    // Return a transient row to the native message interpreter. Do not
    // rewrite the original directory or change any command destinations.
    if (language == "ja" || language == "en")
        bindUnit("unit_006B.cpp", "extern \"C\" unsigned dq5_words(unsigned char *, unsigned);",
             {{"L_0062E2EC:", R"(L_0062E2EC:
    if (c.r[2].d[0]) set32(c.r[16], dq5_words(PS2_RAM, c.r[16].w[0]));)"}});
    bindUnit("unit_0041.cpp", "extern \"C\" bool dq5_resident(unsigned char *, unsigned *);",
             {{"L_00586760:", R"(L_00586760:
    {
        unsigned args[8];
        if (dq5_resident(PS2_RAM, args)) {
            auto actor = c;
            for (unsigned j = 0; j < 4; ++j) {
                actor.r[4+j].sd[0] = args[j];
                actor.f[12+j] = args[4+j];
            }
            actor.r[31].sd[0] = 0x005AC554;
            actor.budget = 500000;
            ps2::call(actor, 0x005864B0, 0);
            dq5_resident(PS2_RAM, nullptr);
        }
    })"}});
    bindUnit("unit_000E.cpp", "extern \"C\" unsigned dq5_material(unsigned);",
             {{"    { c.r[31].sd[0] = static_cast<std::int32_t>(0x004B9D4Cu);", R"(    if (c.r[5].w[0] == 96)
        c.r[5].w[0] += dq5_material(c.r[17].w[0]);
    { c.r[31].sd[0] = static_cast<std::int32_t>(0x004B9D4Cu);)"}});
    // Select the household before the field program creates residents.
    bindUnit("unit_004B.cpp", "extern \"C\" void dq5_household(unsigned char *);",
             {{"L_005AC268:", R"(L_005AC268:
    if (c.r[16].w[0] == 0x0084d950u) dq5_household(PS2_RAM);)"}});
    bindUnit("unit_002A.cpp", "extern \"C\" void dq5_merchant(unsigned char *, unsigned);",
             {{"L_0052B900:", R"(L_0052B900:
    dq5_merchant(PS2_RAM, c.r[4].w[0]);)"}});

    // A field contact mesh can outlive its map when Talk is pressed
    // immediately after returning to the overworld. That allocation now
    // holds textures. Ignore an invalid mesh as for an absent one.
    bindUnit("unit_004E.cpp", "// Validate the resident contact stream.",
             {{"L_005BA4C4:", R"(L_005BA4C4:
    {
        const auto mesh = c.r[18].w[0];
        if ((mesh & 3u) || mesh > 0x01ffffa8u) goto L_005BA940;
        const auto count = ld32(mesh + 24u), list = ld32(mesh + 84u);
        if (count && (!list || (list & 1u) || list >= 0x02000000u ||
                      count > (0x02000000u - list) / 2u)) goto L_005BA940;
    })"}});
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
             {{"L_005119B8:\n", "L_005119B8:\n" + drop},
              {"L_00511AB8:\n", "L_00511AB8:\n" + drop},
              {"L_00511CCC:\n", "L_00511CCC:\n" + join}});
    // Both builders initialize the page and cursor after the final row (42).
    auto books = [&](const char *unit, const char *entry, const char *a, const char *b, bool list) {
        Path path = gen / unit;
        string text = fresh(path);
        for (auto pc : {entry, a, b}) {
            if (!pc)
                continue;
            string mark = string("L_00") + pc + ":\n";
            auto pos = text.find(mark);
            if (pos == string::npos || text.find(mark, pos + 1) != string::npos)
                throw runtime_error("Adventure log binding mismatch");
            string prefix = list && pc != entry ? "if (c.r[17].w[0] == 41) " : "";
            text.insert(pos + mark.size(), "    " + prefix + "dq5_books(0x" + pc + ", c.r[" +
                                               (pc == entry ? "4" : "16") + "].w[0]);\n");
        }
        stage(path, "extern \"C\" void dq5_books(unsigned,unsigned);\n" + text);
    };
    books("unit_0071.cpp", "644010", "644470", "644DB0", true);
    books("unit_0072.cpp", "648220", "6482B8", nullptr, false);
    auto tactics = [&](const char *unit, std::initializer_list<const char *> sites, const string &action) {
        Path path = gen / unit;
        string text = fresh(path);
        for (auto pc : sites) {
            string mark = string("L_00") + pc + ":\n";
            auto pos = text.find(mark);
            if (pos == string::npos || text.find(mark, pos + 1) != string::npos)
                throw runtime_error("Field command binding mismatch");
            string call = string("dq5_tactics(0x") + pc + ")";
            text.insert(pos + mark.size(), "    if (" + call + ") " + action + "\n");
        }
        stage(path, "extern \"C\" bool dq5_tactics(unsigned);\n" + text);
    };
    tactics("unit_0017.cpp", {"4DD4EC", "4DD638"}, "c.r[2].d[0] = 1;");
    bindUnit("unit_0018.cpp", R"(extern "C" bool dq5_tactics(unsigned);
extern "C" unsigned dq5_shop_cursor(unsigned char *, unsigned, unsigned);)",
             {{"L_004E10D4:", R"(L_004E10D4:
    if (dq5_tactics(0x4E10D4)) { c.r[17].d[0] = 6; c.r[2].d[0] = 1; })"},
              {"L_004E10F0:", R"(L_004E10F0:
    if (c.r[17].d[0] == 6 && dq5_tactics(0x4E10F0)) goto L_004E11F0;)"},
              {"L_004E11B0:", "L_004E11B0:\n    dq5_tactics(0x4E11B0);"},
              {"L_004E2B94:", R"(L_004E2B94:
    if (c.r[2].w[0] < 6) c.r[2].d[0] = dq5_shop_cursor(PS2_RAM, c.r[18].w[0], c.r[2].w[0]);)"}});
    const Path unit = gen / "unit_0085.cpp";
    auto code = fresh(unit);
    const string match = "L_00694398:\n    c.f[0] = ld32((c.r[16].w[0] + 352u));";
    auto at = code.find(match);
    const string multiply = "    c.f[0] = fp::ee::mul(c.fcr31, c.f[2], c.f[0]);";
    const auto projectionMul = code.find(multiply, at);
    const auto endProjection = code.find("L_006943E0:", at);
    if (at == string::npos || code.find(match, at + 1) != string::npos ||
        endProjection == string::npos || projectionMul >= endProjection ||
        code.substr(at, projectionMul - at).find("c.f[1] = c.r[2].w[0];") == string::npos)
        throw runtime_error("Projection binding mismatch");
    code.insert(projectionMul, "    dq5_projection(c.r[16].w[0], c.f[0], c.f[1]);\n");
    stage(unit, "extern \"C\" void dq5_projection(unsigned, unsigned &, unsigned &);\n" + code);
    if (fs::exists(gen / "rewards.hpp"))
        throw runtime_error("Previously bound game");
    writeText(gen / "rewards.hpp", readText(rewardsHeader) +
                                       "\nextern \"C\" bool dq5_program(const char *,const char *);\n"
                                       "static const bool dq5_bound=dq5_program(\"" +
                                       disc + "\",\"" + elf + "\");\n");
    for (const auto &[path, contents] : pending)
        writeText(path, contents);
}
} // namespace preparation
