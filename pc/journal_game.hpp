// Included in ps2::quick, on the simulation thread.
namespace diary {
using namespace journey;
inline std::string location;
inline unsigned serial = 0;
inline int pending = -1;
struct Events {
    std::string last, candidate;
    bool battle = false, changed = false;
    unsigned stable = 0, message = 0, wait = 0;
    std::uint64_t previous = 0, began = 0;
    unsigned fastest = 1;
    float previousPen = 0;
    void reset() {
        *this = {};
        talking = false;
        pageRequest = 0;
        ++resetPages;
    }
    void speech(unsigned state) {
        talking = state > 0 && state <= 3;
        if (state == 1 && message != 1) {
            began = g_frames;
            fastest = 1;
            previousPen = 0;
        }
        if (state == 1) {
            unsigned step = hurry ? 32 : rate.load();
            // Advance only the reveal pen. The interpreter still handles
            // line breaks, cue waits and the player's page turn itself.
            float pen;
            unsigned bits = ld32(0x745a78);
            std::memcpy(&pen, &bits, 4);
            unsigned limit = ld16(0x745a74);
            // Follow the native step including each edition's text setting.
            // Never advance while the script is holding the pen still.
            fastest = std::max(step, fastest);
            float delta = pen - previousPen;
            if (step > 1 && delta > 0 && pen >= 0 && pen < limit && limit <= 512) {
                pen = std::min(float(limit), pen + (step >= 8 ? 512.f : delta * float(step - 1)));
                std::memcpy(&bits, &pen, 4);
                st32(0x745a78, bits);
            }
            previousPen = pen;
        }
        if (state == 2 && message == 1 && os::env("DQ5_SAMPLE_LOG") == "1")
            std::fprintf(stderr, "[dialogue] step %u in %llu frames, length %u\n", fastest,
                         (unsigned long long)(g_frames - began), ld16(0x745a74));
        if (state == 2 && message != 2 && ld8(0x745a7c))
            wait = 4;
        if (wait && !--wait)
            pageRequest = ++serial;
        message = state;
    }
    bool tick() {
        if (!playing || g_rep.active)
            return false;
        if (g_frames < previous)
            reset();
        previous = g_frames;
        const auto camera = dq5_camera(true);
        const bool ready = books::view().page == books::game && !books::opening;
        const unsigned state = ready ? ld16(0x7454b2) : 0;
        speech(state);
        if (!ready) {
            stable = 0;
            return false;
        }
        if (camera == 0x81a9a0) {
            location = "BATTLE";
            battle = true;
            stable = 0;
            return false;
        }
        std::string map;
        if (camera == 0x81a770)
            map = "WORLD";
        if (camera == 0x81b480) {
            for (unsigned i = 0; i < 19; i++) {
                auto c = ld8(0x7b7840 + i);
                if (!c)
                    break;
                if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
                    return false;
                map += char(c);
                if (ld8(0x8271cc + i) != c) {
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
        if (state || ld16(0x7451f8) || (ld32(0x7b7804) & 3) != 3) {
            stable = 0;
            return false;
        }
        if (++stable < 40)
            return false;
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

// Resolve labels from this edition's own map directory. Some patch
// editions translate only the enclosing region. Never print asset IDs.
inline std::string place(const std::string &key) {
    if (key.empty() || key == "BATTLE" || key == "WORLD")
        return {};
    auto text = [](unsigned p) {
        std::string s;
        if (p < 0x480000 || p >= 0x1ffffc0)
            return s;
        for (unsigned i = 0; i < 63; i++) {
            unsigned c = ld8(p + i);
            if (!c)
                return s;
            if (c < 32)
                return std::string{};
            s += char(c);
        }
        return std::string{};
    };
    bool chinese = os::env("DQ5_LANGUAGE") == "zh";
    std::string region;
    for (unsigned i = 0x6d28f0; i < 0x6d3a90; i += 8) {
        auto id = text(ld32(i));
        if (id.empty())
            continue;
        bool exact = id == key;
        if (!exact && id != key.substr(0, 2) && id != key.substr(0, 2) + "out")
            continue;
        auto name = text(ld32(i + 4));
        if (name.empty())
            continue;
        if (chinese) {
            bool localized = true;
            for (size_t j = 0; j < name.size(); j++)
                if ((unsigned char)name[j] >= 128) {
                    unsigned c = (unsigned char)name[j++];
                    if (c < 0x88 && c != 0x81)
                        localized = false;
                }
            if (!localized)
                continue;
        }
        if (exact)
            return name;
        region = name;
    }
    return region;
}

inline void store(state::Writer &w, std::vector<std::uint8_t> card, int slot) {
    const bool automatic = slot >= manual;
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
    std::memcpy(footer.name, name.data(), name.size());
    const unsigned id = ++serial;
    photoRequest = id;
    worker().post([dir, slot, automatic, id, f = footer, data = std::move(w.out), card = std::move(card)]() mutable {
        const int target = automatic ? oldest(dir) : slot;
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
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        if (shot.pixels.empty()) {
            notice(4, "Preview unavailable. Save cancelled.");
            return;
        }
        f.wide = shot.wide;
        const auto append = [&](const void *ptr, size_t len) {
            auto bytes = static_cast<const unsigned char *>(ptr);
            data.insert(data.end(), bytes, bytes + len);
        };
        append(shot.pixels.data(), shot.pixels.size() * 4);
        append(&f, sizeof f);
        std::string why;
        if (!write_whole(file, data.data(), data.size(), why)) {
            notice(4, "Save failed: " + why);
            return;
        }
        std::fprintf(stderr, "[journal] wrote slot %d at %s\n", target + 1, f.location);
        if (!automatic)
            notice(1, "Recorded");
    });
}
} // namespace diary
