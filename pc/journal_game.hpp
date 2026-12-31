// Included in ps2::quick, on the simulation thread.
namespace diary {
using namespace journey;
inline std::string location;
inline unsigned serial = 0;
inline int pending = -1;

// Machine and scaled VRAM, with room to append the card and preview.
inline std::size_t captureBytes() {
    const auto scale = std::clamp(video_scale(), 1u, 4u);
    return (54u + 4u * scale * scale) << 20;
}

// Autosaves have a 40-frame settling period. Commit the pages on the file
// worker during that period, before freezing the machine for the snapshot.
// Only empty storage crosses threads. The state and card still come from the
// same safe point, even if the worker is busy or the scale changes.
struct CaptureBuffers {
    std::vector<std::uint8_t> state, card;
    std::mutex mutex;
    bool requested = false;

    void prepare() {
        const auto bytes = captureBytes();
        {
            std::lock_guard guard(mutex);
            if (requested || state.capacity() >= bytes)
                return;
            requested = true;
        }
        worker().post([this, bytes] {
            std::vector<std::uint8_t> data, image;
            try {
                data.resize(bytes);
                image.resize(9u << 20);
            } catch (const std::bad_alloc &) {
                std::lock_guard guard(mutex);
                requested = false;
                return;
            }
            data.clear();
            image.clear();
            std::lock_guard guard(mutex);
            state.swap(data);
            card.swap(image);
            requested = false;
        });
    }
    // The completed write owns these vectors exclusively. Reuse the
    // committed pages on the next transition, including on slow disks.
    void recycle(std::vector<uint8_t> &data, std::vector<uint8_t> &image) {
        data.clear();
        image.clear();
        std::lock_guard guard(mutex);
        if (data.capacity() > state.capacity()) {
            state.swap(data);
            card.swap(image);
        }
    }
    void take(state::Writer &w, std::vector<std::uint8_t> &image) {
        std::lock_guard guard(mutex);
        w.out.swap(state);
        image.swap(card);
    }
};
inline CaptureBuffers buffers;

// Borrow empty autosave storage only for this load. Return it on every
// exit, including a failed capture or restore. A cold load leaves no cache.
struct Rollback {
    state::Writer before;
    std::vector<std::uint8_t> card;
    bool borrowed;
    Rollback() {
        buffers.take(before, card);
        borrowed = before.out.capacity() != 0;
    }
    ~Rollback() {
        if (borrowed) buffers.recycle(before.out, card);
    }
};

struct Events {
    std::string last, candidate;
    bool battle = false, changed = false;
    unsigned stable = 0, message = 0, wait = 0;
    std::uint64_t previous = 0, began = 0;
    unsigned fastest = 1;
    float previousPen = 0;
    void reset() {
        *this = {};
        gs::autosave_lead = 2;
        talking = false;
        livePage = 0;
        pageRequest = 0;
        ++resetPages;
    }
    void speech(unsigned state) {
        talking = state > 0 && state <= 3;
        if (state != 2) livePage = 0;
        if (state == 1 && message != 1) {
            began = g_frames;
            fastest = 1;
            previousPen = 0;
        }
        if (state == 1) {
            unsigned step = hurry ? 32 : rate.load();
            // Advance only the reveal pen. The interpreter still handles
            // line breaks, cue waits and the player's page turn itself.
            auto reveal = game_view().reveal();
            float pen = reveal.pen;
            unsigned limit = reveal.length;
            // Follow the native step including each edition's text setting.
            // Never advance while the script is holding the pen still.
            fastest = std::max(step, fastest);
            float delta = pen - previousPen;
            if (step > 1 && delta > 0 && pen >= 0 && pen < limit && limit <= 512) {
                pen = std::min(float(limit), pen + (step >= 8 ? 512.f : delta * float(step - 1)));
                set_reveal(pen);
            }
            previousPen = pen;
        }
        if (state == 2 && message == 1 && os::env("DQ5_SAMPLE_LOG") == "1")
            std::fprintf(stderr, "[dialogue] step %u in %llu frames, length %u\n", fastest,
                         (unsigned long long)(g_frames - began), unsigned(game_view().reveal().length));
        if (state == 2 && message != 2 && game_view().reveal().started)
            wait = 4;
        if (wait && !--wait) {
            pageRequest = ++serial;
            if (state == 2) livePage = serial;
        }
        message = state;
    }
    bool tick() {
        gs::autosave_lead = 2;
        if (!playing || g_rep.active)
            return false;
        if (g_frames < previous)
            reset();
        previous = g_frames;
        const auto game = game_view();
        const auto camera = game.active();
        const bool ready = books::view().page == books::game && !books::opening;
        if (!ready) inAdventure = false;
        else if (camera == bianca::Scene::field || camera == bianca::Scene::world ||
                 camera == bianca::Scene::battle)
            inAdventure = true;
        const unsigned state = ready ? game.reveal().state : 0;
        speech(state);
        if (!ready) {
            stable = 0;
            return false;
        }
        if (camera == bianca::Scene::battle) {
            location = "BATTLE";
            battle = true;
            stable = 0;
            return false;
        }
        std::string map;
        if (camera == bianca::Scene::world)
            map = "WORLD";
        if (camera == bianca::Scene::field) {
            for (unsigned i = 0; i < 19; i++) {
                auto c = game.mapPrefix()[i];
                if (!c)
                    break;
                if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
                    return false;
                map += char(c);
                if (game.loadingPrefix()[i] != c) {
                    stable = 0;
                    return false;
                }
            }
        }
        if (map.empty()) {
            stable = 0;
            return false;
        }
        location = map;
        if (map != candidate) {
            candidate = map;
            stable = 0;
        }
        changed = !last.empty() && map != last;
        if (state || !game.canWalk()) {
            stable = 0;
            return false;
        }
        if (!stable && automatic && (battle || changed))
            buffers.prepare();
        if (++stable < 40) {
            // Ticks 25–32 and 33–40 each retire one queued present.
            if (stable >= 24 && automatic && (battle || changed) && pending == -1 && requested == -1 && !g_requests.load())
                gs::autosave_lead = stable < 32 ? 1 : 0;
            return false;
        }
        last = map;
        if (!battle && !changed)
            return false;
        if (pending != -1 || requested != -1 || g_requests.load())
            return false;
        bool won = battle;
        battle = changed = false;
        if (!automatic)
            return false;
        std::fprintf(stderr, "[journal] %s at %s frame %llu\n", won ? "battle exit" : "map change", map.c_str(),
                     (unsigned long long)g_frames);
        pending = manual;
        return true;
    }
};
inline Events events;

inline std::string place(const std::string &key) {
    return game_view().place(key, os::env("DQ5_LANGUAGE") == "zh");
}

// State versions 4 onward start with magic, version, the EE tag and
// the CPU. Check the saved story flags before replacing the running
// session. Never restore a state simply to find out if it can be used.
inline constexpr size_t ramOffset = 8 + sizeof(std::uint32_t) + 8 + sizeof(g_cpu);
inline bool requiresDS(const fs::path &file) {
    using namespace bianca::detail;
    std::ifstream f(file, std::ios::binary);
    std::uint8_t value;
    if (!f.seekg(ramOffset + Adventure::address).read(reinterpret_cast<char *>(&value), 1))
        return false;
    auto mode = Adventure::Mode((value & Adventure::mask) >> Adventure::shift);
    if (mode != Adventure::unmarked)
        return mode != Adventure::classic;
    // Legacy expansion records have no explicit story flags.
    std::array<std::uint8_t, 14> record;
    if (!f.seekg(ramOffset + GuestActor::record + 54).read(reinterpret_cast<char *>(record.data()), record.size()))
        return false;
    return GuestActor::legacy({{record.data(), record.size()}}, 0);
}
inline bool store(state::Writer &w, std::vector<std::uint8_t> card, int slot, unsigned exitPhoto = 0) {
    const bool automatic = slot >= manual && slot < lastSession;
    auto dir = states_dir();
    Footer footer{};
    footer.time =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
            .count();
    footer.bytes = w.out.size();
    footer.card = card.size();
    footer.signature = format;
    std::snprintf(footer.location, sizeof footer.location, "%s", location.c_str());
    auto name = place(location);
    std::memcpy(footer.name, name.data(), std::min(name.size(), sizeof footer.name - 1));
    const unsigned id = exitPhoto ? exitPhoto : ++serial;
    if (!exitPhoto) photoRequest = id;
    auto commit = [dir, slot, automatic, id, f = footer, data = std::move(w.out), card = std::move(card)]() mutable {
        // Even checking an existing directory can wait for the filesystem.
        std::error_code error;
        fs::create_directories(dir, error);
        if (error) {
            notice(4, "Could not save: no folder " + os::utf8(dir));
            return false;
        }
        const auto usable = [](const fs::path &p) {
            return !occupied(p) || (readable(p, true) &&
                (!books::enabled() || companions::library() || !requiresDS(p)));
        };
        const int target = automatic ? oldest(dir, usable) : slot;
        if (target < 0 || (!automatic && !usable(path(dir, target)))) {
            if (target < 0 || !readable(path(dir, target), true))
                notice(4, "No writable slot. Existing records were kept.");
            else
                notice(6, "Save protected. Reimport your DS game.");
            return false;
        }
        const auto file = path(dir, target);
        data.insert(data.end(), card.begin(), card.end());
        Photo shot;
        for (int i = 0; i < 100; i++) {
            {
                std::lock_guard guard(lock);
                if (photoId == id) {
                    shot = latest;
                    break;
                }
            }
            if (slot == lastSession) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        if (shot.pixels.empty()) {
            // Preserve the fixed-size layout even if the surface was lost.
            // A fully transparent preview means the image is unavailable.
            std::fprintf(stderr, "[journal] No preview for slot %d. Keeping the record.\n", target + 1);
            shot.pixels.resize(width * height);
        }
        f.wide = shot.wide;
        const auto append = [&](const void *ptr, size_t len) {
            auto bytes = static_cast<const unsigned char *>(ptr);
            data.insert(data.end(), bytes, bytes + len);
        };
        append(shot.pixels.data(), shot.pixels.size() * 4);
        append(&f, sizeof f);
        std::string why;
        auto temporary = file;
        temporary += ".tmp";
        if (occupied(temporary) && (!fs::is_regular_file(fs::symlink_status(temporary)) ||
                                    fs::hard_link_count(temporary) != 1)) {
            notice(4, "Cannot replace the temporary save file.");
            return false;
        }
        if (!write_whole(file, data.data(), data.size(), why)) {
            notice(4, "Save failed: " + why);
            return false;
        }
        std::fprintf(stderr, "[journal] wrote slot %d at %s\n", target + 1, f.location);
        if (automatic) buffers.recycle(data, card);
        if (slot < manual)
            notice(1, "Recorded");
        return true;
    };
    if (exitPhoto) return commit();
    worker().post(std::move(commit));
    return true;
}

// Only the simulation thread serializes at a vblank safe point. Give the
// presenting thread a few frames to supply a preview, never wait for it
// after freezing the machine. Do not steal an outstanding manual request.
constexpr unsigned exitRequest = 64;
inline unsigned exitPhoto{}, exitWait{}, busy{};
inline void prepareExit() {
    if (closing == Exit::idle || g_requests.load() || pending != -1) return;
    if (!exitPhoto) {
        exitPhoto = ++serial;
        photoRequest = exitPhoto;
        exitWait = 0;
        return;
    }
    if (++exitWait < 6) {
        std::lock_guard guard(lock);
        if (photoId != exitPhoto) return;
    }
    g_asked_at = now_ms();
    g_requests.fetch_or(exitRequest);
}
inline void finishExit() {
    const auto source = closing.load();
    if (source == Exit::idle) return;
    std::string why;
    bool saved = false;
    try {
        state::Writer w;
        auto status = game_view().active() == bianca::Scene::unknown ? Serialized::busy : serialize(w, why, captureBytes());
        if (status == Serialized::busy && ++busy < kTries) return;
        if (status == Serialized::done) {
            std::vector<std::uint8_t> card;
            memory_card_image(card, true);
            saved = store(w, std::move(card), lastSession, exitPhoto);
        }
    } catch (const std::exception &e) {
        why = e.what();
    }
    exitPhoto = busy = 0;
    if (!saved) {
        closing = Exit::idle;
        std::fprintf(stderr, "[journal] Exit cancelled, could not save: %s\n", why.c_str());
        notice(9, "Could not save. Check storage or turn off Autosave to exit without saving.");
        return;
    }
    std::fprintf(stderr, "[journal] Last session at frame %llu\n", (unsigned long long)g_frames);
    halt(source == Exit::window ? "window closed" : "quit from the quick menu");
}
// A quick slot contains the card at capture time for comparison only.
// A confirmed load always keeps the current writable card.
inline bool allow_load(const fs::path &file, int slot, std::span<const uint8_t> companion,
                       std::span<const uint8_t> data, CardCheck &check) {
    const bool acknowledged = confirmedCard.exchange(-1) == slot;
    if (books::enabled() && !companions::library() && data.size() >= ramOffset + kRamSize &&
        bianca::detail::GuestActor::needsExpansion(data.data() + ramOffset)) {
        notice(6, "Load cancelled. Reimport your DS game.");
        return false;
    }
    if (!os::env("DQ5_CARD_GUARD").empty() && !g_options.memcard_path.empty()) {
        check = compare_card(file, slot, companion);
        if (check != CardCheck::same) {
            static fs::path pending;
            static std::chrono::steady_clock::time_point until;
            const auto now = std::chrono::steady_clock::now();
            if (!acknowledged || file != pending || now >= until) {
                pending = file;
                until = now + std::chrono::seconds(6);
                const std::string reason = check == CardCheck::different ? "Card differs" : "Card unverified";
                notice(slot >= 0 ? 5 : 8, reason + (slot >= 0 ? ". Select this slot again within 6s to keep your current card."
                                                              : ". Load cancelled. F8 again within 6s loads with current card."));
                std::fprintf(stderr, "[state] %s for %s; load cancelled, repeat within 6 seconds to keep current card.\n",
                             reason.c_str(), os::utf8(file.filename()).c_str());
                return false;
            }
            pending.clear();
        }
    }
    return true;
}
} // namespace diary
