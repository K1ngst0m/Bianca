#pragma once
#include <vector>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string>
#include <string_view>

namespace launch {
// Only publish a receipt once the final executable is in place. A disc
// registration by itself is sufficient for backup and inspection, not play.
inline bool digestText(std::string_view value) {
    return value.size() == 64 && value.find_first_not_of("0123456789abcdef") == value.npos;
}
inline std::string receipt(const std::string &build, const std::string &disc, const std::string &player) {
    if (build.empty() || build.size() > 10 || build.front() == '0' ||
        build.find_first_not_of("0123456789") != build.npos || !digestText(disc) || !digestText(player))
        throw std::invalid_argument("Invalid preparation receipt");
    return build + "\n" + disc + "\n" + player;
}
inline std::string preparedHash(const std::filesystem::path &path, const std::string &build,
                                const std::string &disc) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(path, ec)) || fs::file_size(path, ec) > 256)
        return {};
    std::ifstream in(path, std::ios::binary);
    char data[257];
    in.read(data, sizeof data);
    if (!in.eof() || in.bad())
        return {};
    std::string_view text(data, in.gcount());
    if (text.size() < 65 || !text.ends_with('\n'))
        return {};
    std::string binary(text.substr(text.size() - 65, 64));
    if (!digestText(binary) || text != receipt(build, disc, binary) + "\n")
        return {};
    return binary;
}
struct Option {
    const char *flag, *key;
    std::string value, choices;
    bool supplied = false;

    unsigned index() const {
        unsigned pos = 0;
        std::string_view list(choices);
        for (;;) {
            const auto end = list.find(' ');
            if (list.substr(0, end) == value)
                return pos;
            if (end == list.npos)
                throw std::invalid_argument(std::string(flag) + " expects one of " + choices);
            list.remove_prefix(end + 1);
            ++pos;
        }
    }
    void set(std::string next) {
        if (supplied && (std::string_view(flag) == "--fps" || std::string_view(flag) == "--ui-layout" ||
                         std::string_view(flag) == "--translation" || std::string_view(flag) == "--font-style" ||
                         std::string_view(flag) == "--font-size"))
            throw std::invalid_argument(std::string("Specify only once: ") + flag);
        if (std::string_view(flag) == "--crt-preset")
            for (char &c : next)
                c = char(std::tolower(static_cast<unsigned char>(c)));
        value = std::move(next);
        index();
        supplied = true;
    }
};

struct Options {
    std::vector<Option> rows = {
#define OPTION(name, key, value, choices) {"--" name, key, value, choices},
#include "options.inc"
#undef OPTION
    };
    Option *find(std::string_view arg) {
        for (auto &row : rows)
            if (arg == row.flag)
                return &row;
        return nullptr;
    }
    const Option &get(std::string_view arg) const {
        for (const auto &row : rows)
            if (arg == row.flag)
                return row;
        throw std::logic_error("Unknown session option");
    }
    template <class Set, class Clear> void apply(Set set, Clear clear) const {
        for (const auto &row : rows)
            if (*row.key) {
                if (row.value.empty())
                    clear(row.key);
                else
                    set(row.key, row.value);
            }
    }
};

// Storage roots, platform dialogs and raw replay flags belong to adapters.
// This is the effective session policy for all offline and source launches.
enum class Display { standard, custom, raw, headless };
struct Plan : Options {
    bool full{}, r3{}, crt{}, wide = true, aspectSpecified{}, adjusted{};
    std::string model, scan = "0.72", mask = "0.5";

    const std::string &mode() const { return get("--mode").value; }
    // RecompLauncher sends no translation argument for its Disc text choice.
    // Never change the stored preference when a launch overrides it.
    bool dsEnglish(const std::filesystem::path &keys, bool controlled, bool available) const {
        const auto &choice = get("--translation");
        if (choice.supplied || controlled)
            return choice.value == "ds-en";
        if (!available)
            return false;
        std::ifstream input(keys.parent_path() / "preferences.ini");
        std::string key;
        int base, value;
        while (input >> key >> base >> value)
            if (key == "translation" && base == 0)
                return value == 1;
        return false;
    }
    bool filtered() const { return crt || get("--crt-preset").supplied; }
    bool retro() const { return mode().starts_with("240"); }
    static std::string intensity(const std::string &text) {
        size_t n = 0;
        double value = std::stod(text, &n);
        if (n != text.size() || !(value >= 0 && value <= 1))
            throw std::invalid_argument("Expected a strength from 0 to 1");
        return std::to_string(value);
    }
    // The caller checks for end of input only when a value is needed.
    template <class Next> bool consume(std::string_view arg, Next next) {
        auto eq = arg.find('=');
        auto key = arg.substr(0, eq);
        auto value = [&]() -> std::string {
            return eq == arg.npos ? next() : std::string(arg.substr(eq + 1));
        };
        if (auto *setting = find(key))
            setting->set(value());
        else if (arg == "--wide" || arg == "--experimental-wide" || arg == "--compat") {
            wide = arg != "--compat";
            aspectSpecified = true;
        } else if (arg == "--fullscreen")
            full = true;
        else if (arg == "--r3-speed")
            r3 = true;
        else if (arg == "--crt")
            crt = true;
        else if (key == "--scan" || key == "--mask") {
            adjusted = true;
            (key == "--scan" ? scan : mask) = intensity(value());
        } else if (key == "--model" || arg == "--models") {
            if (!model.empty())
                throw std::invalid_argument("Choose one model.");
            model = arg == "--models" ? "active" : value();
            if (model.empty() || model.size() > 32 ||
                model.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos)
                throw std::invalid_argument(
                    "Model names must use 1-32 lowercase letters, digits or hyphens.");
        } else
            return false;
        return true;
    }
    void validate(Display d) const {
        if (d == Display::custom && get("--crt-preset").supplied)
            throw std::invalid_argument("Use either --crt-preset or --crt-template");
        if (d == Display::raw && (filtered() || adjusted))
            throw std::invalid_argument("Raw shaders replace the CRT pass.");
        if (d == Display::headless && (filtered() || adjusted || full || r3 || retro()))
            throw std::invalid_argument("Presentation options require a window.");
    }
    template <class Set, class Clear> void configure(Display d, Set set, Clear clear) const {
        validate(d);
        apply(set, clear);
        // Both processors' native programs are linked at setup. Opening a
        // game must not load or create executable libraries in a save profile.
        set("PS2_VU_LIVE", "0");
        set("PS2_EE_LIVE", "0");
        set("PS2_IOP_LIVE", "0");
        clear("PS2_TEST_CARD_DIRTY");
        set("PS2_SPU2_KON_LATE", "1");
        const bool window = d != Display::headless;
        if (window)
            set("DQ5_CARD_GUARD", "1");
        set("DQ5_BATTLE_SPEED", window ? "1" : "0");
        set("DQ5_R3_SPEED", r3 ? "1" : "0");
        if (wide)
            clear("DQ5_COMPAT");
        else
            set("DQ5_COMPAT", "1");
        if (window || (wide && aspectSpecified))
            set("DQ5_EXPERIMENTAL_WIDE", "1");
        else
            clear("DQ5_EXPERIMENTAL_WIDE");
        if (mode() != "native")
            set("PS2_SCALE", mode() == "hd" ? "2" : "1");
        for (auto name : {"DQ5_CRT_SHADER", "DQ5_CRT_DIR", "DQ5_CRT_CUSTOM", "DQ5_CRT_ON", "DQ5_FIELDS",
                          "DQ5_RETRO", "DQ5_CRT_PRESET"})
            clear(name);
        if (!window)
            return;
        clear("PS2_BLIT_SHADER");
        if (mode() == "240i")
            set("PS2_PRESENT_SKIP", "0");
        set("DQ5_PC_MENU", "1");
        if (d == Display::raw)
            return;
        const auto &filter = get("--crt-preset");
        set("DQ5_CRT_PRESET", std::to_string(filter.supplied ? filter.index() : 0));
        set("DQ5_CRT_ON", filtered() ? "1" : "0");
        set("DQ5_CRT_CUSTOM", d == Display::custom ? "1" : "0");
        set("DQ5_FIELDS", mode() == "240i" ? "1" : "0");
        set("DQ5_RETRO", retro() ? "1" : "0");
    }
    std::string shader(std::string text, bool filter) const {
        auto replace = [&](std::string_view key, std::string_view value) {
            size_t at = text.find(key);
            if (at == text.npos)
                throw std::invalid_argument("Missing display placeholder " + std::string(key));
            while (at != text.npos) {
                text.replace(at, key.size(), value);
                at = text.find(key, at + value.size());
            }
        };
        replace("@CRT@", filter ? "true" : "false");
        replace("@RETRO@", retro() ? "true" : "false");
        replace("@FIELDS@", mode() == "240i" ? "true" : "false");
        replace("@SCAN@", scan);
        replace("@MASK@", mask);
        return text;
    }
};

// Both hosts enumerate the same resource names. Hash serialization stays
// local to each host so existing Mod profiles remain addressable.
inline std::vector<std::string> resources(const std::filesystem::path &base, bool translation = false) {
    namespace fs = std::filesystem;
    if (fs::is_symlink(base) || fs::is_symlink(base / "DATA") || !fs::is_directory(base / "DATA"))
        throw std::runtime_error("Expected a mods/DATA directory.");
    std::vector<std::string> names;
    for (const auto &p : fs::recursive_directory_iterator(base / "DATA")) {
        if (p.is_symlink())
            throw std::runtime_error("Mod entries cannot be links.");
        if (p.is_directory())
            continue;
        auto name = p.path().lexically_relative(base).generic_string();
        if (!p.is_regular_file() || name.find_first_of("\r\n") != name.npos)
            throw std::runtime_error("Expected regular Mod files.");
        if (translation && !(name.starts_with("DATA/MAP/") || name.starts_with("DATA/FIELD/") ||
                             name == "DATA/FONT/dq5.msf" || name == "DATA/FONT/system.msd" ||
                             name == "DATA/BTL/btldata.dat" || name == "DATA/EVENTFLAG/flaglist.tbl"))
            throw std::runtime_error("Unsupported language resource: " + name);
        names.push_back(name);
    }
    if (names.empty())
        throw std::runtime_error("No Mod files under mods/DATA.");
    std::sort(names.begin(), names.end());
    return names;
}
} // namespace launch
