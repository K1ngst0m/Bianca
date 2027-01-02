// Included by the SDL host. Each value is paired with its launcher default.
// A change in the launcher replaces just that choice, not the whole profile.
namespace preferences {
enum Key {
    look,
    textures,
    scale,
    sharp,
    crop,
    full,
    crt,
    wide,
    layout,
    exp,
    gold,
    speed,
    encounters,
    drops,
    recruits,
    reveal,
    autos,
    mode,
    fps,
    portraits,
    fontStyle,
    speakerBox,
    fontSize,
    translation,
    invertX,
    quickAction,
    itemIcons,
    battlePortraits,
    portraitFrame,
    cameraZoom,
    count
};
constexpr int maximum[count] = {5, 1, 4, 2, 4, 1, 9, 1, 1, 8, 8, 8, rates::maximum, rates::maximum, rates::maximum,
                                8, 1, 2, journey::rateCount - 1, 1, typography::count - 1, 1, typography::FontSize::count - 1, 1, 1, 1, 1, 1, 1, journey::zoomMax};
inline std::array<int, count> initial, current;
static std::string path() {
    return ps2::os::utf8(ps2::os::path(g_keys_path).parent_path() / "preferences.ini");
}
constexpr const char *keys[count] = {"filter", "textures", "scale",    "text",     "crop",     "fullscreen", "crt",
                                     "wide",   "layout",   "exp",      "gold",     "speed",      "encounters",
                                     "drops",  "recruits", "dialogue", "autosave", "mode",       "fps",
                                     "portraits", "font-style", "speaker-box", "font-size",
                                     "translation", "invert-x", "quick-action", "item-icons", "battle-portraits", "portrait-frame", "zoom-out"};
// One writer owns preferences.ini.tmp. Only whole snapshots cross the
// thread boundary, so consecutive edits can share one durable write.
struct Writer {
    std::mutex mutex;
    std::condition_variable wake;
    std::thread worker;
    bool dirty = false, closing = false;
    std::string pending;

    static void write(const std::string &file, const std::string &contents) {
        if (!ps2::os::replace_file(file, contents.data(), contents.size()))
            std::fprintf(stderr, "[preferences] unable to write settings\n");
    }

    void run(const std::string &file) {
        std::unique_lock lock(mutex);
        for (;;) {
            wake.wait(lock, [this] { return dirty || closing; });
            if (!dirty) break;
            auto data = std::move(pending);
            dirty = false;
            lock.unlock();
            write(file, data);
            lock.lock();
        }
    }

    void save(std::string data) {
        if (!worker.joinable()) {
            try {
                worker = std::thread(&Writer::run, this, path());
            } catch (const std::system_error &) {
                return write(path(), data);
            }
        }
        {
            std::lock_guard lock(mutex);
            pending = std::move(data);
            dirty = true; // An empty profile restores launcher defaults.
        }
        wake.notify_one();
    }

    void finish() {
        if (!worker.joinable()) return;
        {
            std::lock_guard lock(mutex);
            closing = true;
        }
        wake.notify_one();
        worker.join();
    }

    ~Writer() { finish(); }
};
static Writer writer;

static void persist() {
    std::string data;
    for (int i = 0; i < count; i++)
        if (initial[i] != current[i])
            data += std::string(keys[i]) + " " + std::to_string(initial[i]) + " " + std::to_string(current[i]) + "\n";
    writer.save(std::move(data));
}
static void save(Key id, int value) {
    if (current[id] == value)
        return;
    current[id] = value;
    persist();
}
static int crtValue() {
    return int(g_crt_preset) * 2 + int(g_dq5_crt);
}
static void load(bool &fullscreen) {
    initial = {g_look,
               1,
               g_scale_now,
               g_sharp_now,
               g_overscan,
               fullscreen,
               crtValue(),
               ps2::g_options.widescreen,
               ps2::gs::dq5_ui_wide(),
               1,
               1,
               1,
               0,
               0,
               0,
               1,
               1,
               g_retro ? (ps2::os::env("DQ5_FIELDS") == "1" ? 2 : 1) : 0,
               journey::rateIndex(ps2::os::env("DQ5_FPS")),
               0,
               0,
               0,
               typography::FontSize::normal, 0, 0, 0};
    for (int i = 0; i < 6; i++)
        initial[exp + i] = int(dq5_boost(i, 0));
    current = initial;
    std::ifstream f(ps2::os::path(path()));
    std::string key;
    int base, n;
    bool stale = false;
    while (f >> key >> base >> n) {
        for (int i = 0; i < count; i++)
            if (key == keys[i]) {
                if (base != initial[i]) {
                    stale = true;
                    break;
                }
                if (i == cameraZoom && n % journey::zoomStep) break;
                if (n < (i == cameraZoom ? journey::zoomMin : 0) || n > maximum[i] ||
                    (!n && (i == scale || (i >= exp && i <= speed))) ||
                    (i == reveal && n != 1 && n != 2 && n != 4 && n != 8))
                    break;
                current[i] = n;
            }
    }
    f.close();
    if (stale)
        persist();
    for (int i = 0; i < 6; i++)
        for (int j = 0; j <= maximum[exp + i] && int(dq5_boost(i, 0)) != current[exp + i]; j++)
            dq5_boost(i, 1);
    journey::custom = g_crt_custom || !crt_available();
    if (journey::custom)
        current[mode] = initial[mode];
    journey::mode = current[mode];
    journey::motion = current[fps];
    journey::itemIcons = current[itemIcons] != 0;
    journey::battlePortraits = current[battlePortraits] != 0;
    journey::setCameraZoom(current[cameraZoom]);
    journey::portraitFrame = current[portraitFrame] != 0;
    std::fprintf(stderr, "[preferences] fps %s item-icons %d battle-portraits %d portrait-frame %d\n",
                 journey::rateName(current[fps]).c_str(), current[itemIcons], current[battlePortraits], current[portraitFrame]);
    // Explicit launch choices only override this session. Keep the profile
    // intact until the player changes Font Style in Picture settings.
    const auto style = ps2::os::env("DQ5_FONT_STYLE");
    typography::style = typography::selected(style, current[fontStyle]);
    std::fprintf(stderr, "[preferences] font-style %s\n", typography::options[typography::style]);
    using Size = typography::FontSize;
    Size::index = Size::selected(ps2::os::env("DQ5_FONT_SIZE"), current[fontSize]);
    std::fprintf(stderr, "[preferences] font-size %d\n", Size::percent[Size::index]);
    controls::invertX = current[invertX] != 0;
    controls::quickAction = current[quickAction] != 0;
    const auto status = ps2::os::env("DQ5_TRANSLATION_STATUS");
    using Text = controls::Text;
    controls::text = status == "available" ? Text::available : status == "external" ? Text::external :
                     status == "disc" ? Text::needDisc : Text::needImport;
    controls::english = controls::text == Text::available ? current[translation] != 0
                                                         : ps2::os::env("BIANCA_TRANSLATION") == "ds-en";
    std::fprintf(stderr, "[preferences] translation %s (%s) invert-x %d quick-action %d\n",
                 controls::english ? "ds-en" : "original", status.c_str(), current[invertX], current[quickAction]);
    journey::speakerBox = current[speakerBox] != 0;
    journey::portraits = current[portraits] != 0;
    journey::textures = current[textures] != 0;
    g_retro = current[mode] != 0;
    g_look = current[look];
    g_overscan = current[crop];
    if (!g_crt_custom) {
        g_crt_preset = unsigned(current[crt] / 2);
        g_dq5_crt = current[crt] & 1;
    }
    g_scale_now = g_scale_next = g_retro ? 1 : current[scale];
    g_sharp_now = g_sharp_next = current[sharp];
    ps2::os::set_env("PS2_SCALE", std::to_string(g_scale_now));
    ps2::os::set_env("PS2_SHARP_2D", std::to_string(g_sharp_now));
    journey::sharp = g_sharp_now;
    g_sharp_locked = false;
    ps2::set_video_scale(g_scale_now);
    fullscreen = current[full];
    ps2::g_options.widescreen = current[wide];
    ps2::gs::dq5_set_ui_wide(current[layout]);
    journey::automatic = current[autos] != 0;
    journey::rate = current[reveal];
    journey::playing = books::enabled();
    apply_video_options();
    mapping::load();
    std::fprintf(stderr,
                 "[preferences] scale %d crop %d sharp %d CRT %d wide %d layout %d dialogue %d auto %d boosts %d %d %d "
                 "%d %d %d\n",
                 current[scale], current[crop], current[sharp], current[crt], current[wide], current[layout],
                 current[reveal], current[autos], current[exp], current[gold], current[speed], current[encounters],
                 current[drops], current[recruits]);
}
} // namespace preferences
