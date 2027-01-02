#pragma once
#include "logs.hpp"
#include "guest_actor.hpp"

namespace bianca::native {
using namespace ps2;
using Adventure = detail::Adventure;
inline void beginAdventure(Adventure::Mode mode) { Adventure::set(g_ram, mode); }
inline bool expandedAdventure() { return detail::GuestActor::needsExpansion(g_ram); }

enum class FieldMenu { other, commands, plan, mixer };
inline FieldMenu fieldMenu() {
    if (ld32(0x7058e8) != 0x9cdaf0 || ld16(0x7451fa) != 1)
        return FieldMenu::other;
    const auto depth = ld16(0x7451f8);
    if (depth == 1)
        return FieldMenu::commands;
    if (ld16(0x7451fc) == 7) {
        if (depth == 2)
            return FieldMenu::plan;
        if (depth == 3 && ld16(0x7451fe) == 40)
            return FieldMenu::mixer;
    }
    return FieldMenu::other;
}

struct Input {
    unsigned edge() const { return ld32(0x9cdaf0 + 84); }
    unsigned repeat() const { return ld32(0x9cdaf0 + 88); }
    void press(unsigned mask) const { st32(0x9cdaf0 + 84, mask); }
    void hold(unsigned mask) const { st32(0x9cdaf0 + 88, mask); }
};

class Window : public Input {
    unsigned address;
    // The native text area runs from +0x108 to +0x858. Use only the
    // single-column rows needed by Settings, including its Back command.
    // The first 14 rows hold 64 bytes each and the next ones 40.
    static constexpr unsigned maxRows = 16, longRows = 14;
    static constexpr unsigned size(unsigned row) { return row < longRows ? 64 : 40; }
    static constexpr unsigned offset(unsigned row) {
        return row < longRows ? 0x108 + 64 * row : 0x108 + 64 * longRows + 40 * (row - longRows);
    }
    static void writeLine(unsigned a, const std::string &text, unsigned limit = 64) {
        // Drop an invalid line whole rather than splitting a double-byte glyph.
        if (text.size() >= limit) {
            st8(a, 0);
            return;
        }
        static const bool english = (os::env("DQ5_LANGUAGE") == "en" || os::env("DQ5_LANGUAGE") == "es" || os::env("DQ5_LANGUAGE") == "it");
        for (unsigned char c : text)
            st8(a++, english && c == ' ' ? 0xaf : c);
        st8(a, 0);
    }

  public:
    Window() : address(0) {}
    explicit Window(unsigned handle) : address(handle >= 0x720000 && handle < 0x743da0 ? handle : 0) {}
    explicit operator bool() const { return address != 0; }
    bool operator==(const Window &w) const { return address == w.address; }
    unsigned row() const { return address ? ld16(address + 0x874) : 0; }
    void select(unsigned value) const {
        if (address)
            st16(address + 0x874, value);
    }
    void line(unsigned index, const std::string &value) const {
        static_assert(offset(maxRows) <= 0x858);
        if (address && index < maxRows)
            writeLine(address + offset(index), value, size(index));
    }
    void title(const std::string &value) const {
        if (address)
            writeLine(address + 0x8b4, value);
    }
    void layout(unsigned x, unsigned y, unsigned width, unsigned height, unsigned rows) const {
        if (!address || rows > maxRows)
            return;
        st16(address + 0x862, width);
        st16(address + 0x864, height);
        st16(address + 0x866, height);
        st16(address + 0x86c, x);
        st16(address + 0x86e, y);
        st16(address + 0x870, rows);
    }
};

class Task : public Input {
    unsigned p;

  public:
    enum class Kind { none, title, home, card, sync };
    enum class Control {
        command = 28,
        sound = 0xcac,
        volume = 0xc98,
        tempo = 0xcc4,
        finish = 0xc8c,
        device = 8,
        confirm = 0xbf8
    };
    Kind kind;
    Task(unsigned event, unsigned address) : p(address), kind(Kind::none) {
        switch (event) {
        case 0x648220:
            kind = Kind::title;
            break;
        case 0x6482b8:
            kind = Kind::home;
            break;
        case 0x644010:
            kind = Kind::card;
            break;
        case 0x644470:
        case 0x644db0:
            kind = Kind::sync;
            break;
        }
    }
    bool valid() const {
        return kind != Kind::none && p >= 0x100000 && p <= 0x2000000 - 0xcd0 && ld32(0x7058e8) == 0x9cdaf0;
    }
    unsigned token() const { return p; }
    unsigned state() const { return ld32(p); }
    unsigned stage() const { return ld32(p + 8); }
    unsigned mode() const { return ld32(p + 0xc10); }
    unsigned number() const { return ld32(p + 0xc04); }
    unsigned level(unsigned i) const { return ld32(p + 0xca0 + 4 * i); }
    unsigned stereo() const { return ld16(0x745388); }
    bool primary() const { return p == 0x9c1528; }
    bool fresh() const { return primary() && ld32(0x9c1500) == 8; }
    void target(unsigned slot) const {
        if (primary() && slot > 0 && slot <= 42)
            st32(0x70579c, slot - 1);
    }
    void homeRow(unsigned row) const { st32(p + 32, row); }
    void firstDevice() const { st32(p + 0xc00, 0); }
    void book(unsigned id) const { st32(p + 0xc04, id); }
    void load() const { st32(p, 16); }
    void list() const { st32(p, 5); }
    Window listWindow() const { return Window(ld32(p + 20)); }
    Window dialog() const { return Window(ld32(p + 0xbf8)); }
    unsigned page() const { return ld32(p + 0xbec); }
    bool choose(Control control, unsigned value) const {
        unsigned w = ld32(p + unsigned(control));
        if (w < 0x72e6b0 || w >= 0x743da0)
            return false;
        Window(w).select(value);
        return true;
    }
};
struct Index {
    unsigned latest = 0, empty = 0;
    bool blank = false, valid = false;
    bool used[43]{};
    // Stable across slot moves and independent of directory timestamps.
    std::uint64_t identities[43]{};
    // The directory entry used by the game's list renderer, not the save body.
    std::array<std::array<unsigned char, 68>, 43> summary{};
    bool indexed = false;
    bool publish() const {
        constexpr unsigned manager = 0x9aa850;
        if (!indexed || !latest || ld32(manager + 0x15fa0))
            return false;
        for (unsigned slot = 1; slot <= 42; ++slot) {
            st32(manager + 0x16bbc + 4 * slot, used[slot] ? 1 : 2);
            if (used[slot])
                for (unsigned i = 0; i < 68; ++i)
                    st8(manager + 0x16050 + slot * 68 + i, summary[slot][i]);
        }
        st8(manager + 0x15fad, 1);
        return true;
    }
    void read() {
        *this = {};
        std::vector<std::uint8_t> bytes;
        if (!memory_card_image(bytes, true) || bytes.empty())
            return;
        blank = std::all_of(bytes.begin(), bytes.end(), [](auto c) { return c == 255; });
        if (blank) {
            valid = true;
            empty = 1;
            return;
        }
        iop::mcfs::Card card(bytes.data(), bytes.size());
        std::vector<iop::mcfs::Entry> dirs;
        std::string why;
        if (!card.ok() || !card.list("", dirs, why))
            return;
        indexed = true;
        std::uint64_t best = 0;
        for (auto &dir : dirs) {
            auto &s = dir.name;
            unsigned id = number(s);
            if (!dir.folder() || !id)
                continue;
            if (used[id])
                indexed = false;
            used[id] = true;
            iop::mcfs::Entry file;
            std::vector<std::uint8_t> body;
            if (!adventure(card, s, file, body)) {
                indexed = false;
                continue;
            }
            std::copy_n(body.data() + 4, 68, summary[id].begin());
            auto &key = identities[id];
            key = 14695981039346656037ull;
            for (auto b : body)
                key = (key ^ b) * 1099511628211ull;
            if (!latest || file.modified >= best) {
                best = file.modified;
                latest = id;
            }
        }
        for (unsigned i = 1; i <= 42; i++)
            if (!used[i]) {
                empty = i;
                break;
            }
        valid = true;
    }
};

} // namespace bianca::native
