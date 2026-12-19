// Included by system.cpp. All guest memory access happens on the game thread.
// The PC menu routes choices through the same adventure log tasks as the disc.
#pragma once
#include "menu.hpp"
#include "field.hpp"
#include "../iop/mcfs.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <chrono>

namespace books {
using namespace ps2;
namespace fs = std::filesystem;
static fs::path folder() { return os::path(g_options.memcard_path).parent_path(); }
static constexpr int range[] = {2, 5, 5, 8};
static std::once_flag initialized;
void configure(unsigned index, int step) {
    std::call_once(initialized, [] {
        std::ifstream file(folder() / "new-game.ini");
        int x;
        for (unsigned i = 0; i < 4 && file >> x; ++i)
            if (x >= 0 && x < range[i])
                audio[i] = x;
    });
    if (!step || index >= 4)
        return;
    audio[index] = (int(audio[index]) + range[index] + step) % range[index];
    const auto path = folder() / "new-game.ini";
    std::error_code ec;
    if (fs::is_symlink(path, ec) ||
        (fs::exists(path, ec) && (!fs::is_regular_file(path, ec) || fs::hard_link_count(path, ec) != 1)))
        return;
    std::ofstream file(path);
    for (auto &value : audio)
        file << value.load() << '\n';
    file.close();
    if (!file)
        std::fprintf(stderr, "[books] cannot save defaults\n");
}

struct Index {
    unsigned latest = 0, empty = 0;
    bool blank = false, valid = false;
    bool used[43]{};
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
            if (!dir.folder() || s.size() != 15 || s.compare(0, 13, "BISLPM-65555-") || s[13] < '0' || s[13] > '4' ||
                s[14] < '0' || s[14] > '9')
                continue;
            unsigned id = 10 * (s[13] - '0') + s[14] - '0';
            if (!id || id > 42)
                continue;
            if (used[id]) indexed = false;
            used[id] = true;
            iop::mcfs::Entry file;
            std::vector<std::uint8_t> body;
            if (!card.find(s + "/" + s, file, why) || file.folder() || file.length != 0x15bb0 ||
                !card.read(s + "/" + s, body, why) || body.size() != file.length ||
                body[4] != 100 || body[5] || body[6] || body[7] ||
                std::find(body.begin()+9, body.begin()+18, 0) == body.begin()+18 ||
                std::find(body.begin()+40, body.begin()+72, 0) == body.begin()+72) {
                indexed = false;
                continue;
            }
            std::copy_n(body.data()+4, 68, summary[id].begin());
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

// The launcher verifies and indexes these copies by SHA-256 on its next run.
static bool backup(unsigned slot) {
    std::vector<std::uint8_t> bytes;
    if (!memory_card_image(bytes, true) || bytes.empty())
        return false;
    std::error_code ec;
    auto dir = folder() / "before-delete";
    fs::create_directories(dir, ec);
    if (ec || fs::is_symlink(dir, ec) || ec)
        return false;
    auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    auto path = dir / (std::to_string(stamp) + "-book-" + std::to_string(slot) + ".ps2");
    if (fs::exists(path, ec) || ec)
        return false;
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    out.close();
    if (!out) {
        fs::remove(path, ec);
        return false;
    }
    std::ifstream check(path, std::ios::binary);
    std::vector<std::uint8_t> saved(bytes.size());
    if (!check.read(reinterpret_cast<char *>(saved.data()), saved.size()) || saved != bytes) {
        check.close();
        fs::remove(path, ec);
        return false;
    }
    std::fprintf(stderr, "[books] backed up card before deleting log %u\n", slot);
    return true;
}
static constexpr unsigned Confirm = 0x2000, Cancel = 0x4000;
struct Session {
    Index index;
    unsigned action = 0, target = 0, lastTask = 0, lastMode = 0, lastState = 0;
    std::uint64_t warningUntil = 0;
    bool entered = false, back = false, haveBackup = false, ready = false;
    std::uint64_t touched = 0, restored = 0, camera = 0;
    void show(Page p, unsigned message = 0, unsigned row = 0, unsigned choice = 0) {
        if (p == error)
            warningUntil = frame_count() + 105;
        else if (frame_count() < warningUntil)
            return;
        if (p != load && restored) {
            restored = camera = 0;
            arrival = Arrival::idle;
        }
        auto value = View{p, action, index.latest, index.empty, message, row, choice}.pack();
        if (display.exchange(value) != value)
            std::fprintf(stderr, "[books] %llu page %u action %u latest %u free %u target %u\n",
                         (unsigned long long)frame_count(), p, action, index.latest, index.empty, target);
    }
    void homePage(unsigned p, unsigned keys) {
        if (!ready) {
            configure(0, 0);
            index.read();
            if (!entered)
                action = index.latest ? resume : create;
            if (!selectable(action, {home, action, index.latest, index.empty, 0}))
                action = index.latest ? resume : index.empty ? create : settings;
            entered = true;
            ready = true;
            target = 0;
            back = false;
            haveBackup = false;
            pointer = 0;
            show(home, index.valid ? 0 : 15);
            st32(keys + 84, 0);
            return;
        }
        unsigned hit = pointer.exchange(0);
        if (editing.load()) {
            // Keep the title task and its sound driver running. Only the
            // settings page can consume input while it is in front.
            st32(keys + 84, 0);
            st32(keys + 88, 0);
            return;
        }
        unsigned key = ld32(keys + 84);
        unsigned repeat = ld32(keys + 88);
        if (hit && selectable((hit - 1) & 7, view()))
            action = (hit - 1) & 7;
        else if (repeat & 0x50050) {
            do
                action = (action + ((repeat & 0x10010) ? 5 : 1)) % 6;
            while (!selectable(action, view()));
        }
        st32(keys + 84, 0);
        show(home, index.valid ? 0 : 15);
        if (!(key & 0x340a) && hit < 9)
            return;
        if (action == settings || action == leave) {
            request = action;
            return;
        }
        if (!selectable(action, view()))
            return;
        unsigned row = action == create ? 1 : action == manage ? 2 : 0;
        target = action == create ? index.empty : index.latest;
        if (!choose(p + 28, row))
            return;
        st32(p + 32, row);
        st32(keys + 84, Confirm);
        show(action == create ? name : action == resume ? load : scan);
    }
    // Window controls have a cursor in the same place on all three discs.
    static bool choose(unsigned handle, unsigned value) {
        unsigned w = ld32(handle);
        if (w < 0x72e6b0 || w >= 0x743da0)
            return false;
        st16(w + 0x874, value);
        return true;
    }
    void title(unsigned p, unsigned keys) {
        unsigned phase = ld32(p), stage = ld32(p + 8);
        if (phase == 6)
            return;
        ready = false;
        if (phase == 1 || phase == 5) {
            entered = false;
            return;
        }
        if (phase != 8 || stage == 14)
            return;
        if (stage == 1) {
            show(name);
            return;
        }
        show(save);
        configure(0, 0);
        switch (stage) {
        case 5:
            if (!choose(p + 0xcac, audio[0]))
                return;
            // The radio button updates the mixer on the non-confirming tick.
            if (ld16(0x745388) != 1 - audio[0]) {
                st32(keys + 84, 0);
                return;
            }
            break;
        case 4:
            // Let the slider call its own volume handlers. Changing the
            // cursor alone would leave the actual mixer at its old gain.
            for (unsigned i = 0; i < 2; i++) {
                auto current = ld32(p + 0xca0 + 4 * i), wanted = audio[1 + i].load();
                if (current == wanted)
                    continue;
                if (!choose(p + 0xc98, i))
                    return;
                st32(keys + 84, 0);
                st32(keys + 88, current < wanted ? 0x20 : 0x80);
                return;
            }
            break;
        case 3:
            if (!choose(p + 0xcc4, audio[3]))
                return;
            break;
        case 7:
            break;
        case 8:
            if (!choose(p + 0xc8c, 0))
                return;
            break;
        default:
            return;
        }
        st32(keys + 84, Confirm);
    }
    // Native I/O task: modes 0 load, 1 create, 2 church, 3 erase.
    // Leave user-facing choices (book, overwrite, deletion) to the game.
    // Only an entirely erased device may follow the format branch.
    void card(unsigned p, unsigned keys) {
        const unsigned state = ld32(p), mode = ld32(p + 0xc10);
        bool fresh = p == 0x9c1528 && ld32(0x9c1500) == 8;
        if (p != lastTask || state != lastState || mode != lastMode) {
            std::fprintf(stderr, "[books] %llu mode %u step %u\n", (unsigned long long)frame_count(), mode, state);
            if (state == 1 || !lastTask || !index.valid) {
                index.read();
                back = false;
                haveBackup = false;
                if (fresh)
                    target = index.empty;
                if (mode == 2)
                    target = 0;
            }
            if (state == 9)
                back = true;
            lastTask = p;
            lastState = state;
            lastMode = mode;
        }
        auto press = [&](unsigned mask) { st32(keys + 84, mask); };
        if (state == 7 && frame_count() < warningUntil) {
            press(0);
            return;
        }
        if (mode == 0 && state == 0x11 && !restored)
            restored = frame_count();
        auto pending = fresh ? save : action == resume ? load : scan;
        if (mode == 2)
            pending = church;
        // Enter the original load task directly, retaining its file checks,
        // error handling, game-state restoration and IOP file ownership.
        if (mode == 0 && p == 0x9c1528 && !back) {
            if (state == 3 && target && index.valid && index.used[target] && index.publish()) {
                st32(p + 0xc00, 0);
                if (action == resume) {
                    st32(p + 0xc04, target);
                    st32(p, 16);
                } else {
                    st32(p, 5);
                }
                press(0);
                std::fprintf(stderr, "[books] indexed card, opening %s\n", action == resume ? "log" : "list");
                return;
            }
            if (state == 19) {
                st32(p, 16);
                show(load);
                return;
            }
        }
        if (state == 3) {
            if (!choose(p + 8, 0))
                return;
            press(back ? Cancel : Confirm);
            show(pending);
        } else if (state == 7) {
            if (fresh || (action == resume && mode == 0 && target)) {
                auto listWindow = ld32(p + 20);
                unsigned chosen = ld32(p + 0xbec) * 7 + (listWindow ? ld16(listWindow + 0x874) : 7) + 1;
                if (target && chosen == target && index.used[target] != fresh) {
                    press(Confirm);
                    show(pending);
                } else {
                    press(Cancel);
                    show(error, 15);
                }
            } else {
                const auto window = ld32(p + 20);
                unsigned row = window && mode != 2 ? ld16(window + 0x874) + 1 : 0;
                show(list, mode == 3 ? 8 : mode == 2 ? 12 : 1, row <= 7 ? row : 0);
            }
        } else if (state == 0x19 || state == 0x1a) {
            if (index.blank && (mode == 1 || mode == 2)) {
                if (state == 0x1a) {
                    if (!choose(p + 0xbf8, 0))
                        return;
                }
                press(Confirm);
                show(save);
            } else {
                press(Cancel);
                show(error, 15);
            }
        } else if (state == 0x15 && mode == 3) {
            unsigned number = ld32(p + 0xc04);
            auto dialog = ld32(p + 0xbf8);
            if (!haveBackup && (ld32(keys + 84) & 0x3402) && (!dialog || ld16(dialog + 0x874) == 0)) {
                haveBackup = backup(number);
                if (!haveBackup) {
                    press(Cancel);
                    show(error, 10);
                    return;
                }
            }
            const unsigned choice = dialog ? ld16(dialog + 0x874) : 2;
            show(list, 8, number && number <= 42 ? (number-1)%7 + 1 : 0, choice < 2 ? 1 + choice : 0);
        } else if (state == 0x14 || state == 0x15 || state == 8 || state == 10 || state == 11) {
            show(list, mode == 3 ? 8 : 12);
        } else if (state == 0x18 && mode == 3) {
            show(deleted);
            press(Confirm);
        } else if (state == 0xf) {
            show(saved);
            press(Confirm);
        } else if (state == 0x10 || state == 0x11 || state == 0x13)
            show(load);
        else if (state == 0xc || state == 0xd || state == 0xe || state == 0x1c || state == 0x1d || state == 0x1e)
            show(save);
        else if (state == 0x16 || state == 0x17)
            show(erase);
        else if (state == 1 || state == 2 || state == 4 || state == 5 || state == 6 || state == 9)
            show(pending);
        else
            show(game);
    }
    void handle(unsigned event, unsigned p) {
        touched = frame_count();
        opening = false;
        auto keys = ld32(0x7058e8);
        if (keys != 0x9cdaf0)
            return;
        if (event == 0x648220)
            title(p, keys);
        if (event == 0x6482b8)
            homePage(p, keys);
        if (event == 0x644010)
            card(p, keys);
        if ((event == 0x644470 || event == 0x644db0) && target && p == 0x9c1528)
            st32(0x70579c, target - 1);
    }
};
static Session session;
void reset() {
    field::reset();
    opening = false; // returning from a snapshot
    arrival = Arrival::idle;
    editing = false;
    session = {};
    display = 0;
    pointer = 0;
    request = 0;
}
void tick() {
    field::tick();
    auto f = frame_count();
    // The card task exits well before the restored scene is on screen.
    // Keep the panel through the black interval. Bound the wait for
    // scenes without a normal field fade and for headless replays.
    if (session.restored && f >= session.touched && view().page == load) {
        if (!session.camera && dq5_camera(true)) {
            session.camera = f;
            arrival = Arrival::waiting;
        }
        if (arrival != Arrival::visible && f - session.restored < 1800 &&
            (!session.camera || f - session.camera < 120))
            return;
        std::fprintf(stderr, "[books] %llu load panel closed (camera %llu, fade %d)\n",
                     (unsigned long long)f, (unsigned long long)session.camera, arrival == Arrival::visible);
        session.restored = session.camera = 0;
        arrival = Arrival::idle;
        display = 0;
    }
    if (f < session.touched || (display.load() && f > session.touched + 10)) {
        display = 0;
        if (f < session.touched)
            session = {};
    }
}
} // namespace books
extern "C" void dq5_books(unsigned event, unsigned p) {
    if (books::enabled())
        books::session.handle(event, p);
}
