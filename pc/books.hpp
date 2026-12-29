// Included by system.cpp. All guest memory access happens on the game thread.
// The PC menu routes choices through the same adventure log tasks as the disc.
#pragma once
#include "menu.hpp"
#include "cartridge.hpp"
#include "../engine/tasks.hpp"
#include "field.hpp"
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
    bianca::native::Index index;
    using Task = bianca::native::Task;
    unsigned action = 0, target = 0, lastTask = 0, lastMode = 0, lastState = 0;
    std::uint64_t warningUntil = 0;
    bool entered = false, back = false, haveBackup = false, ready = false;
    unsigned storyChoice{}, reading{};
    // A hint only, keyed by the exact save body. The in-game flags remain
    // authoritative after a restore, even on an imported or renamed card.
    fs::path hint(unsigned slot) const {
        if (!slot || slot > 42 || !index.identities[slot])
            return {};
        return folder() / "expanded-logs" / std::to_string(index.identities[slot]);
    }
    bool protectedLog(unsigned slot) const {
        if (companions::library())
            return false;
        std::error_code ec;
        const auto path = hint(slot);
        return !path.empty() && fs::is_regular_file(path, ec);
    }
    void remember(unsigned slot) const {
        const auto path = hint(slot);
        if (path.empty())
            return;
        std::error_code ec;
        fs::create_directories(path.parent_path(), ec);
        if (ec || fs::is_symlink(path.parent_path(), ec) || ec ||
            fs::is_symlink(path, ec) || fs::exists(path, ec) || ec)
            return;
        std::ofstream(path) << "DS\n";
    }
    using Adventure = bianca::native::Adventure;
    Adventure::Mode story = Adventure::unmarked;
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
    void homePage(Task task) {
        if (!ready) {
            configure(0, 0);
            index.read();
#ifndef __EMSCRIPTEN__
            auto last = journey::path(quick::states_dir(), journey::lastSession);
            hasSession = journey::automatic && journey::readable(last, true) &&
                         (companions::library() || !quick::diary::requiresDS(last));
#endif
            const bool returned = !entered && desk::catalog().enabled && !os::env("BIANCA_RESULT").empty();
            if (!entered)
                action = (hasSession || index.latest) ? resume : create;
            if (!selectable(action, {home, action, index.latest, index.empty, 0}))
                action = index.latest ? resume : index.empty ? create : settings;
            entered = true;
            ready = true;
            storyChoice = reading = 0;
            story = Adventure::unmarked;
            target = 0;
            back = false;
            haveBackup = false;
            pointer = 0;
            if (returned) { action=manage; show(home,200,1); }
            else show(home, index.valid ? 0 : 15);
            task.press(0);
            return;
        }
        unsigned hit = pointer.exchange(0);
        if (editing.load()) {
            // Keep the title task and its sound driver running. Only the
            // settings page can consume input while it is in front.
            task.press(0);
            task.hold(0);
            return;
        }
        unsigned key = task.edge();
        unsigned repeat = task.repeat();
        if (view().manager()) {
            task.press(0);
            task.hold(0);
            const auto v = view();
            const unsigned page = v.message - 200;
            const auto &rows = desk::catalog().pages[page];
            unsigned n = v.row - 1;
            if (key & Cancel) {
                if (v.choice) show(home,v.message,v.row);
                else if (page) show(home,200,page+1);
                else show(home);
                return;
            }
            if (hit && !v.choice) n = n/7*7 + ((hit-1)&7);
            else if (!v.choice && (repeat & 0x50050))
                n = (n + ((repeat & 0x10010) ? rows.size()-1 : 1)) % rows.size();
            if (n>=rows.size()) return;
            if (!(key & 0x340a) && hit<9) {
                show(home,v.message,n+1,v.choice);
                return;
            }
            const auto &item = rows[n];
            if (item.kind == desk::back) {
                if (page) show(home,200,page+1);
                else show(home);
                return;
            }
            if (item.kind != desk::erase) {
                if (!item.code) show(home,200+item.kind,1);
                else if (!v.choice) show(home,v.message,n+1,1);
                else {
                    auto job = os::env("BIANCA_JOB");
                    auto command = std::to_string(item.code);
                    if (job.empty() || !os::replace_file(job,command.data(),command.size())) {
                        show(home, v.message, n+1);
                        return;
                    }
                    desk::result = item.code;
                    restart = true;
                    request = leave;
                }
                return;
            }
            if (!index.latest) return;
        } else if (storyChoice) {
            task.press(0);
            task.hold(0);
            if (key & Cancel) {
                storyChoice = 0;
                show(home);
                return;
            }
            if (hit && ((hit - 1) & 7) < 2)
                storyChoice = 1 + ((hit - 1) & 7);
            else if (repeat & 0x50050)
                storyChoice = 3 - storyChoice;
            show(home, 0, 0, storyChoice);
            if (!(key & 0x340a) && hit < 9)
                return;
            story = storyChoice == 2 ? Adventure::remaster : Adventure::classic;
            storyChoice = 0;
        } else {
            if (hit && selectable((hit - 1) & 7, view()))
                action = (hit - 1) & 7;
            else if (repeat & 0x50050) {
                do
                    action = (action + ((repeat & 0x10010) ? 5 : 1)) % 6;
                while (!selectable(action, view()));
            }
            task.press(0);
            show(home, index.valid ? 0 : 15);
            if (!(key & 0x340a) && hit < 9)
                return;
            if (action == manage && desk::catalog().enabled) {
                show(home,200,1);
                return;
            }
            if (action == resume && hasSession) {
                task.hold(0);
                request = openSession;
                return;
            }
            if (action == settings || action == leave) {
                request = action;
                return;
            }
            if (!selectable(action, view()))
                return;
            if (action == create && companions::library()) {
                storyChoice = 2;
                show(home, 0, 0, storyChoice);
                return;
            }
        }
        unsigned row = action == create ? 1 : action == manage ? 2 : 0;
        target = action == create ? index.empty : index.latest;
        if (!task.choose(Task::Control::command, row))
            return;
        task.homeRow(row);
        task.press(Confirm);
        show(action == create ? name : action == resume ? load : scan);
    }
    void title(Task task) {
        unsigned phase = task.state(), stage = task.stage();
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
            if (!task.choose(Task::Control::sound, audio[0]))
                return;
            // The radio button updates the mixer on the non-confirming tick.
            if (task.stereo() != 1 - audio[0]) {
                task.press(0);
                return;
            }
            break;
        case 4:
            // Let the slider call its own volume handlers. Changing the
            // cursor alone would leave the actual mixer at its old gain.
            for (unsigned i = 0; i < 2; i++) {
                auto current = task.level(i), wanted = audio[1 + i].load();
                if (current == wanted)
                    continue;
                if (!task.choose(Task::Control::volume, i))
                    return;
                task.press(0);
                task.hold(current < wanted ? 0x20 : 0x80);
                return;
            }
            break;
        case 3:
            if (!task.choose(Task::Control::tempo, audio[3]))
                return;
            break;
        case 7:
            break;
        case 8:
            if (!task.choose(Task::Control::finish, 0))
                return;
            break;
        default:
            return;
        }
        task.press(Confirm);
    }
    // Native I/O task: modes 0 load, 1 create, 2 church, 3 erase.
    // Leave user-facing choices (book, overwrite, deletion) to the game.
    // Only an entirely erased device may follow the format branch.
    void card(Task task) {
        const unsigned state = task.state(), mode = task.mode();
        bool fresh = task.fresh();
        if (fresh && mode == 1 && story != Adventure::unmarked)
            bianca::native::beginAdventure(story);
        if (task.token() != lastTask || state != lastState || mode != lastMode) {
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
            if (mode == 0 && (state == 0x10 || state == 0x11)) {
                reading = task.number();
                if (!reading && action == resume)
                    reading = target;
            }
            if (state == 0xf && (mode == 1 || mode == 2) && bianca::native::expandedAdventure()) {
                auto before = index;
                index.read();
                for (unsigned i = 1; i <= 42; ++i)
                    if (index.identities[i] && index.identities[i] != before.identities[i])
                        remember(i);
            }
            lastTask = task.token();
            lastState = state;
            lastMode = mode;
        }
        auto press = [&](unsigned mask) { task.press(mask); };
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
        if (mode == 0 && task.primary() && !back) {
            if (state == 3 && target && index.valid && index.used[target] && index.publish()) {
                task.firstDevice();
                if (action == resume) {
                    task.book(target);
                    task.load();
                } else {
                    task.list();
                }
                press(0);
                std::fprintf(stderr, "[books] indexed card, opening %s\n", action == resume ? "log" : "list");
                return;
            }
            if (state == 19) {
                task.load();
                show(load);
                return;
            }
        }
        if (state == 3) {
            if (!task.choose(Task::Control::device, 0))
                return;
            press(back ? Cancel : Confirm);
            show(pending);
        } else if (state == 7) {
            if (fresh || (action == resume && mode == 0 && target)) {
                auto listWindow = task.listWindow();
                unsigned chosen = task.page() * 7 + (listWindow ? listWindow.row() : 7) + 1;
                if (target && chosen == target && index.used[target] != fresh) {
                    press(Confirm);
                    show(pending);
                } else {
                    press(Cancel);
                    show(error, 15);
                }
            } else {
                const auto window = task.listWindow();
                if ((mode == 2 || mode == 3) && window && (task.edge() & 0x340a)) {
                    const auto slot = task.page() * 7 + window.row() + 1;
                    // Never let the native overwrite/erase confirmation see
                    // the input for a protected log with missing resources.
                    if (protectedLog(slot)) {
                        press(0);
                        task.hold(0);
                        show(error, missingExpansion);
                        return;
                    }
                }
                unsigned row = window && mode != 2 ? window.row() + 1 : 0;
                show(list, mode == 3 ? 8 : mode == 2 ? 12 : 1, row <= 7 ? row : 0);
            }
        } else if (state == 0x19 || state == 0x1a) {
            if (index.blank && (mode == 1 || mode == 2)) {
                if (state == 0x1a) {
                    if (!task.choose(Task::Control::confirm, 0))
                        return;
                }
                press(Confirm);
                show(save);
            } else {
                press(Cancel);
                show(error, 15);
            }
        } else if (state == 0x15 && mode == 3) {
            unsigned number = task.number();
            auto dialog = task.dialog();
            if (!haveBackup && (task.edge() & 0x3402) && (!dialog || dialog.row() == 0)) {
                haveBackup = backup(number);
                if (!haveBackup) {
                    press(Cancel);
                    show(error, 10);
                    return;
                }
            }
            const unsigned choice = dialog ? dialog.row() : 2;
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
    void handle(Task task) {
        if (view().page == repair)
            return;
        touched = frame_count();
        opening = false;
        if (!task.valid())
            return;
        if (task.kind == Task::Kind::title)
            title(task);
        if (task.kind == Task::Kind::home)
            homePage(task);
        if (task.kind == Task::Kind::card)
            card(task);
        if (task.kind == Task::Kind::sync && target)
            task.target(target);
    }
};
static Session session;
void reset() {
    field::reset();
    restingCards = 0;
    opening = false; // returning from a snapshot
    arrival = Arrival::idle;
    editing = false;
    session = {};
    display = 0;
    pointer = 0;
    request = 0;
}
void tick() {
    restingCards.store(game_view().restingCards(), std::memory_order_relaxed);
    if (view().page == repair)
        return;
    auto f = frame_count();
    auto page = view().page;
    // Card reads finish asynchronously. Test the restored flags once the
    // scene is bound, before the load panel can expose any player controls.
    if (enabled() && !opening && (page == game || (page == load && session.restored)) &&
        game_view().active() != bianca::Scene::unknown) {
        if (bianca::native::expandedAdventure()) {
            if (session.reading)
                session.remember(session.reading);
            if (!companions::library()) {
                std::fprintf(stderr, "[books] protected adventure. Reimport the DS game to continue.\n");
                display = View{repair, 0, 0, 0, 0}.pack();
                arrival = Arrival::idle;
                // Both rendering modes install a vblank callback. The
                // compiler's keep-alive hook is only installed on Windows.
                if (!g_options.on_vblank)
                    ps2::halt("DS content required");
                return;
            }
        }
        session.reading = 0;
    }
    field::tick();
    // The card task exits well before the restored scene is on screen.
    // Keep the panel through the black interval. Bound the wait for
    // scenes without a normal field fade and for headless replays.
    if (session.restored && f >= session.touched && view().page == load) {
        if (!session.camera && game_view().active() != bianca::Scene::unknown) {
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
#include "../engine/dispatch.hpp"
