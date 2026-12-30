// Local read-only audit. Print only IDs, counts and coverage masks.
#include "pc/companion_game.hpp"
#include <charconv>
#include <iostream>
#ifdef BIANCA_DISC_AUDIT
#include "src/disc.hpp"
#include "tools/scene_data.hpp"

// The v12 snapshot contains an untouched EE memory image. Work on a
// private copy and verify the rollback used before serialization.
int checkBattle(const char *path) {
    using namespace companions::story;
    std::ifstream file(path, std::ios::binary);
    std::vector<unsigned char> ram(0x2000000);
    char magic[12];
    if (!file.read(magic, sizeof magic) || std::memcmp(magic, "PS2STATE\x0c\0\0\0", sizeof magic) ||
        !file.seekg(0x5c4).read(reinterpret_cast<char *>(ram.data()), ram.size()))
        throw std::runtime_error("Expected a v12 Japanese battle snapshot");
    auto original = ram;
    labels.update(ram.data());
    if (labels.changes.empty()) throw std::runtime_error("No battle tables loaded");
    bianca::detail::Memory mem{ram};
    unsigned records = 0, missed = 0;
    auto check = [&](std::string_view value, unsigned address) {
        // Japanese punctuation and spacing are still required by this font.
        for (size_t i = 0; i < value.size(); ++i) {
            if (static_cast<unsigned char>(value[i]) < 128) continue;
            constexpr std::string_view punctuation = "\x40\x41\x44\x48\x49\x66\x68";
            if (static_cast<unsigned char>(value[i]) == 0x81 && i + 1 < value.size() &&
                punctuation.find(value[i + 1]) != std::string_view::npos) {
                ++i;
                continue;
            }
            std::cerr << "Unexpected non-English text at " << address << '\n';
            ++missed;
            break;
        }
    };
    for (unsigned i = 0; i < 511; ++i) {
        const auto begin = mem.half(0x762fc0 + i * 2), end = mem.half(0x762fc2 + i * 2);
        if (begin >= end || end > 0x9c00) continue;
        const auto at = 0x7633c0 + begin;
        if (!ram[at]) continue;
        ++records;
        check({reinterpret_cast<const char *>(ram.data() + at), size_t(end - begin)}, at);
    }
    auto table = [&](unsigned base, unsigned stride, unsigned size, unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            const auto at = base + i * stride;
            check(mem.string(at, size, true), at);
        }
    };
    table(labels.inventory, 160, 24, std::size(articles));
    table(0x75c960, 124, 20, std::size(skills));
    for (unsigned i = 0; i < std::size(monsters); ++i) {
        // These are unused development slots in the Japanese bestiary.
        if (i == 126 || i == 203 || i == 204 || i == 210 || i == 212) continue;
        const auto at = 0x74e1b2 + 72 * i;
        check(mem.string(at, 22, true), at);
    }
    struct Cell {
        unsigned address, capacity, hash;
        const char *caption;
    };
    static constexpr Cell cells[]{
#include "engine/english_labels.inc"
    };
    for (auto c : cells) {
        if (c.address >= 0x7526e0 && c.address < 0x7526e0 + 260 * 160)
            c.address = labels.inventory + (c.address - 0x7526e0);
        check(mem.string(c.address, c.capacity, true), c.address);
    }
    std::cerr << records << " battle records, " << labels.changes.size() << " changed cells, " << missed
              << " missed\n";
    labels.restore(ram.data());
    if (ram != original) throw std::runtime_error("Display labels leaked into save memory");
    return missed || records != 357;
}

template <class Check> void checkDisc(Disc &disc, bool jp, Check check) {
    using namespace bianca::local;
    unsigned scenes = 0;
    for (const auto &[path, extent] : disc.members()) {
        if (!path.starts_with("DATA/MAP/") && !path.starts_with("DATA/FIELD/")) continue;
        std::string_view name(path);
        constexpr std::string_view suffix = ".chaindata.lz";
        if (!name.ends_with(suffix)) continue;
        name.remove_suffix(suffix.size());
        name.remove_prefix(name.rfind('/') + 1);
        const auto pos = name.rfind('_');
        if (pos != name.npos &&
            (name.substr(pos) == "_blk" || name.find_first_not_of("0123456789", pos + 1) == name.npos))
            continue;
        if (extent.size > 32 * 1024 * 1024) throw std::runtime_error("Oversized scene");
        auto data = inflate(disc.load(extent));
        messages(data, !jp, [&](unsigned id, unsigned page, std::string_view text) {
            if (page) throw std::runtime_error("Unexpected multi-page field message");
            check(id, text);
            ++scenes;
        });
    }
    auto dir = disc.load(disc.find("DATA/FONT/system.msd"));
    size_t count = number(dir, 8);
    if (!scenes || !begins(dir, "MSDA") || number(dir, 4) != 0x10000 || number(dir, 12) || !count ||
        count > (dir.size() - 16) / 12)
        throw std::runtime_error("Invalid script directory");
    for (size_t i = 0; i < count; ++i) {
        const size_t row = 16 + 12 * i, start = number(dir, row + 8);
        const auto pages = dir[row + 4];
        size_t end = start;
        if (start < 16 + 12 * count || !pages) throw std::runtime_error("Invalid system record");
        for (unsigned n = 0; n < pages; ++n) {
            if (end >= dir.size()) throw std::runtime_error("Bad page offset");
            while (end < dir.size() && dir[end])
                ++end;
            if (end++ == dir.size()) throw std::runtime_error("Unterminated page");
        }
        if (end > start + 1)
            check(number(dir, row),
                  std::string_view(reinterpret_cast<const char *>(dir.data() + start), end - start - 1));
    }
    std::cerr << scenes << " field records\n";
}
#endif

int main(int argc, char **argv) try {
    using namespace companions::story;
#ifdef BIANCA_DISC_AUDIT
    if (argc == 3 && std::string_view(argv[1]) == "--battle") return checkBattle(argv[2]);
#endif
    bool fromDisc = argc == 5 && std::string_view(argv[3]) == "--disc";
    if ((!fromDisc && argc != 3 && argc != 4) ||
        (std::string_view(argv[1]) != "ja" && std::string_view(argv[1]) != "en"))
        return 2;
    const bool jp = std::string_view(argv[1]) == "ja";
    std::ifstream input(argv[2], std::ios::binary);
    Words words;
    if (!words.read(input)) return 2;
    std::ifstream baseline;
    if (argc == 4) baseline.open(argv[3]);
    unsigned row = 0, lost = 0, gained = 0, inventories = 0, missed = 0, supplemented = 0, pages = 0;
    std::vector<unsigned char> ram(0x2000000);
    auto check = [&](unsigned id, std::string_view source) {
        // Exercise the same page-count, scratch space and length checks as the game.
        constexpr unsigned dir = 0x500000, text = dir + 32;
        const unsigned count = 1 + std::count(source.begin(), source.end(), '\0');
        unsigned header[]{id, count, text};
        if (source.size() >= ram.size() - text) throw std::runtime_error("Message too large");
        std::memcpy(ram.data() + dir, header, sizeof header);
        std::memcpy(ram.data() + text, source.data(), source.size());
        ram[text + source.size()] = 0;
        unsigned key = target(id), mask = 0;
        bool supplement = false;
        for (unsigned i = 0; i < 8; ++i) {
            auto result = bianca::detail::translation::message(
                ram.data(), dir, [&](unsigned actual, std::string_view bytes, unsigned, bool) {
                    if (actual != id || bytes != source) throw std::runtime_error("Wrong source bounds");
                    auto decision = words.resolve(actual, bytes, jp, 1 + i / 2, i % 2);
                    supplement |= decision.origin == Words::Origin::supplement;
                    return decision.line;
                });
            if (result != dir) mask |= 1u << i;
        }
        if (!characterInventory(id)) pages += count;
        if (characterInventory(id))
            ++inventories;
        else if (mask != 255) {
            ++missed;
            std::cerr << "Untranslated message " << id << " at row " << row + 1 << '\n';
        }
        if (supplement) ++supplemented;
        ++row;
        if (argc == 4) {
            unsigned ordinal, previous, oldKey, oldMask;
            if (!(baseline >> ordinal >> previous >> oldKey >> oldMask) || ordinal != row || previous != id)
                throw std::runtime_error("Invalid baseline");
            if ((oldMask & ~mask) || (oldMask && oldKey != key)) {
                ++lost;
                std::cerr << "Regression at row " << row << " message " << id << '\n';
            }
            if (mask & ~oldMask) ++gained;
        }
        std::cout << row << ' ' << id << ' ' << key << ' ' << mask << '\n';
    };
    if (fromDisc) {
#ifdef BIANCA_DISC_AUDIT
        Disc disc(argv[4]);
        checkDisc(disc, jp, check);
#else
        return 2;
#endif
    } else {
        unsigned id;
        std::string hex;
        while (std::cin >> id) {
            if (!(std::cin >> hex) || hex.size() % 2) return 2;
            std::string source;
            for (size_t i = 0; i < hex.size(); i += 2) {
                unsigned value;
                auto p = hex.data() + i;
                auto r = std::from_chars(p, p + 2, value, 16);
                if (r.ec != std::errc{} || r.ptr != p + 2) return 2;
                source += char(value);
            }
            check(id, source);
        }
        if (!std::cin.eof()) return 2;
    }
    std::cerr << pages << " text pages excluding inventories\n";
    if (!row || (argc == 4 && !(baseline >> std::ws).eof())) return 2;
    std::cerr << row << " rows\n";
    if (argc == 4) std::cerr << lost << " regressions, " << gained << " gains\n";
    std::cerr << supplemented << " supplemental, " << inventories << " font inventories, " << missed << " missed\n";
    return lost || missed;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 2;
}
