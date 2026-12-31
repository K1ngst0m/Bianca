// Included by the GPU implementation after its texture and palette copies.
// Replaces uploaded textures with the images of a PCSX2 pack. The file names
// come from texture_pack.hpp. Everything here runs on the drawing thread.
namespace replacement {
constexpr std::uint32_t none = 0xFFFFFFFFu;
constexpr std::uint32_t kWords = 64u << 20;                 // 256 MB of the decoded buffer, about 48 of the largest textures
constexpr std::uint32_t kFrameWords = 6u << 20;             // uploads between two pictures, so a new scene does not stall
constexpr std::uint64_t kKeepFrames = 120;                  // a texture drawn this recently keeps its place, and one that found none waits this long

class Pack {
  public:
    // The folder comes from the player. Without one nothing below ever runs.
    void open() {
        const auto folder = os::env("BIANCA_TEXTURES");
        if (folder.empty() || folder == "0") return;
        const auto from = std::chrono::steady_clock::now();
        const auto count = texture_pack::scan(os::path(folder), [&](const texture_pack::Name &name, const std::filesystem::path &file) {
            if (!names.emplace(name, static_cast<std::uint32_t>(items.size())).second) return false;
            items.push_back({file});
            return true;
        });
        if (!count) {
            std::fprintf(stderr, "[textures] no replacement textures in the selected folder\n");
            return;
        }
        loader.start([](const std::filesystem::path &file, texture_pack::Image &image) {
            return decode_png_rgba_ps2(os::utf8(file), image.width, image.height, image.pixels, true);
        });
        if (!loader.running()) return;
        // The renderer keeps its processor copy of the uploads and palettes up to date.
        g_tex_overrides_enabled = true;
        if (g_state_vram_1x.size() < kMemorySize) g_state_vram_1x.assign(kMemorySize, 0);
        if (g_dump_clut.size() < kClutSlots) g_dump_clut.assign(kClutSlots, {});
        journey::texturePack = true;
        std::fprintf(stderr, "[textures] %zu replacements found in %.0f ms\n", count,
                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    }
    bool active() const { return !items.empty() && loader.running() && journey::textures.load(std::memory_order_relaxed); }
    bool waiting() const { return active() && !capacity && !refused; }

    // The part of the decoded buffer after `before` words that the images may use.
    std::uint32_t reserve(std::uint64_t before) {
        if (!active()) return 0;
        WGPULimits limits = WGPU_LIMITS_INIT;
        wgpuDeviceGetLimits(g_device, &limits);
        const auto most = std::min({limits.maxStorageBufferBindingSize, limits.maxBufferSize, std::uint64_t(1) << 30}) / 4;
        const auto room = most > before ? std::min<std::uint64_t>(kWords, most - before) : 0;
        if (room < kWords / 8) {
            refused = true;
            std::fprintf(stderr, "[textures] the graphics driver has no room for replacement textures\n");
            return 0;
        }
        begin = static_cast<std::uint32_t>(before);
        capacity = static_cast<std::uint32_t>(room);
        space = {{begin, capacity}};
        for (auto &item : items)
            if (item.state == State::resident) item.state = State::unread;
        return capacity;
    }

    // Before a batch: point its set-ups at the images that are in place and ask for the others.
    void plan(std::uint32_t *setups, std::uint32_t count, const std::uint32_t *shapes, std::uint32_t shapeCount) {
        if (!capacity || !active()) return;
        receive();
        bool counted = false;
        for (std::uint32_t i = 0; i < count; ++i) {
            auto *w = setups + i * kSetupWords;
            if (!(w[0] & 2u)) continue;
            const auto id = find(w);
            if (id == none) continue;
            Item &item = items[id];
            if (item.state == State::unread) {
                if (frame < item.retry) continue;
                // Letters and panels that the HD interface paints never show their texture.
                if (!counted) {
                    drawn.assign(count, false);
                    for (std::uint32_t q = 0; q < shapeCount; ++q) {
                        const auto *shape = shapes + q * kPrimWords;
                        if (shape[0] < count && shape[1] >> 16 < 32768u) drawn[shape[0]] = true;
                    }
                    counted = true;
                }
                if (!drawn[i]) continue;
                item.state = State::reading;
                loader.ask({id, item.file, 1u << (w[15] & 0xFFu), 1u << (w[15] >> 8), cut_out(w)});
            } else if (item.state == State::resident) {
                item.serial = g_serial;
                item.frame = frame;
                w[24] = 0x80000000u | static_cast<std::uint32_t>(item.shift) << 28 | item.offset;
            }
        }
    }

  private:
    enum class State : std::uint8_t { unread, reading, resident, unusable };
    struct Item {
        std::filesystem::path file;
        State state = State::unread;
        std::uint8_t shift = 0;
        std::uint32_t offset = 0, words = 0;
        std::uint64_t serial = 0, frame = 0, retry = 0;
    };

    // The item for a set-up's texture as it is in memory now.
    std::uint32_t find(const std::uint32_t *w) {
        const std::uint32_t tw = w[15] & 0xFFu, th = w[15] >> 8;
        const auto inside = [](std::uint32_t mode, std::uint32_t region, std::uint32_t size) {
            return mode < 2 || ((region & 0x3FFu) < (1u << size) && (region >> 16) < (1u << size));
        };
        if (!inside((w[7] >> 24) & 3u, w[18], tw) || !inside((w[7] >> 26) & 3u, w[19], th)) return none;
        std::uint64_t ident = 0;
        if (rendered(pages(w[12], w[13], w[14], 0, 0, (1 << tw) - 1, (1 << th) - 1)) || !texture_id(w, ident)) return none;
        std::uint64_t key = mix64(ident, palette_id(w));
        for (const auto v : {w[0] & (8192u | 32768u), w[16], w[17], w[20]}) key = mix64(key, v);
        if (const auto it = known.find(key); it != known.end()) return it->second;
        if (known.size() >= 32768) known.clear();
        texture_pack::Name name;
        std::uint32_t id = none;
        if (describe(w, ident, name)) {
            auto it = names.find(name);
            if (it == names.end()) {  // the same image drawn with or without its alpha
                name.bits ^= 1u << 14;
                it = names.find(name);
            }
            if (it != names.end()) id = it->second;
        }
        known.emplace(key, id);
        return id;
    }

    bool describe(const std::uint32_t *w, std::uint64_t ident, texture_pack::Name &name) {
        const std::uint32_t psm = w[14], tw = w[15] & 0xFFu, th = w[15] >> 8;
        const bool eight = psm == PSMT8 || psm == PSMT8H, four = psm == PSMT4 || psm == PSMT4HL || psm == PSMT4HH;
        const bool indexed = eight || four;
        if (!indexed && psm != PSMCT32 && psm != PSMCT24 && psm != PSMCT16 && psm != PSMCT16S) return false;
        flush_pending_vram_copies();
        name.bits = psm | tw << 6 | th << 10 | (w[0] & 8192u ? 1u << 14 : 0u);
        if (!indexed && psm != PSMCT32) name.bits |= (w[20] & 0xFFu) << 15 | (w[0] & 32768u ? 1u << 23 : 0u) | (w[20] >> 8 & 0xFFu) << 24;
        auto it = hashes.find(ident);
        if (it == hashes.end()) {
            if (hashes.size() >= 32768) hashes.clear();
            it = hashes.emplace(ident, contents(w, indexed)).first;
        }
        name.texture = it->second;
        if (indexed) {
            const auto colors = palette(w, eight);
            name.palette = texture_pack::xxh3::hash(reinterpret_cast<const std::uint8_t *>(colors.data()), eight ? 1024 : 64);
        }
        return name.texture != 0;
    }

    static std::array<std::uint32_t, 256> palette(const std::uint32_t *w, bool eight) {
        const auto &slot = g_dump_clut[w[22] % kClutSlots];
        std::array<std::uint32_t, 256> colors{};
        const std::uint32_t start = eight ? 0u : (w[17] & 15u) * 16u;
        for (std::uint32_t i = 0; i < (eight ? 256u : 16u); ++i) {
            const auto e = slot[(start + i) & 511u];
            colors[i] = w[16] == PSMCT32 || w[16] == PSMCT24 ? e : expand16_1x(e, w);
        }
        return colors;
    }

    // The game's texture if its shape is cut out by a palette with clear entries. The loader
    // compares the edges of the replacement with it.
    static std::vector<std::uint32_t> cut_out(const std::uint32_t *w) {
        const std::uint32_t psm = w[14], width = 1u << (w[15] & 0xFFu), height = 1u << (w[15] >> 8);
        const bool eight = psm == PSMT8 || psm == PSMT8H;
        if (!(w[0] & 8192u) || (!eight && psm != PSMT4 && psm != PSMT4HL && psm != PSMT4HH)) return {};
        const auto colors = palette(w, eight);
        if (std::none_of(colors.begin(), colors.begin() + (eight ? 256 : 16), [](auto v) { return v >> 24 == 0; })) return {};
        flush_pending_vram_copies();
        std::vector<std::uint32_t> out(static_cast<std::size_t>(width) * height);
        for (std::uint32_t y = 0; y < height; ++y)
            for (std::uint32_t x = 0; x < width; ++x) out[y * width + x] = colors[read_pixel_1x(w + 25, x, y) & (eight ? 255u : 15u)];
        return out;
    }

    // PCSX2 hashes whole blocks in reading order. It reads texel by texel when a texture is
    // smaller than a block or its format leaves part of each word to something else.
    std::uint64_t contents(const std::uint32_t *w, bool indexed) {
        const std::uint32_t psm = w[14], width = 1u << (w[15] & 0xFFu), height = 1u << (w[15] >> 8);
        const std::uint32_t *f = w + 25;
        const std::uint32_t across = psm == PSMT4 ? 32u : psm == PSMT8 ? 16u : 8u, down = psm == PSMCT32 ? 8u : 16u;
        bytes.clear();
        if ((psm == PSMT8 || psm == PSMT4 || psm == PSMCT32) && width >= across && height >= down) {
            for_cells(f, 0, 0, width - 1, height - 1, [&](std::uint32_t b, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) {
                const auto *p = g_state_vram_1x.data() + (b & 16383u) * 256u;
                bytes.insert(bytes.end(), p, p + 256);
            });
        } else {
            for (std::uint32_t y = 0; y < height; ++y)
                for (std::uint32_t x = 0; x < width; ++x) {
                    const auto raw = read_pixel_1x(f, x, y);
                    if (indexed) bytes.push_back(static_cast<std::uint8_t>(raw));
                    else
                        for (const auto v = convert_texel_1x(w, raw); const int shift : {0, 8, 16, 24}) bytes.push_back(static_cast<std::uint8_t>(v >> shift));
                }
        }
        return texture_pack::xxh3::hash(bytes.data(), bytes.size());
    }

    // Finished files go to the graphics chip, a few for each picture.
    void receive() {
        if (counter != frame_count()) counter = frame_count(), ++frame, sent = 0;
        texture_pack::Loader::Result result;
        while (sent < kFrameWords && loader.take(result)) {
            Item &item = items[result.id];
            item.words = static_cast<std::uint32_t>(result.image.words.size());
            if (!item.words) {
                item.state = State::unusable;
                std::fprintf(stderr, "[textures] cannot use %s\n", os::utf8(item.file.filename()).c_str());
                continue;
            }
            if (!place(item)) {  // everything in place is on the screen: the original stays
                item.state = item.words > capacity ? State::unusable : State::unread;
                item.retry = frame + kKeepFrames;
                continue;
            }
            item.shift = static_cast<std::uint8_t>(result.image.shift);
            item.state = State::resident;
            item.serial = 0;
            item.frame = frame;
            post::drain();
            wt::write(g_queue, g_decoded, static_cast<std::uint64_t>(item.offset) * 4, result.image.words.data(), static_cast<std::size_t>(item.words) * 4);
            sent += item.words;
        }
    }

    bool place(Item &item) {
        for (;;) {
            for (auto it = space.begin(); it != space.end(); ++it) {
                if (it->second < item.words) continue;
                item.offset = it->first;
                const auto rest = it->second - item.words;
                space.erase(it);
                if (rest) space.emplace(item.offset + item.words, rest);
                return true;
            }
            Item *oldest = nullptr;
            for (auto &other : items)
                if (other.state == State::resident && other.serial != g_serial && other.frame + kKeepFrames < frame && (!oldest || other.frame < oldest->frame)) oldest = &other;
            if (!oldest) return false;
            oldest->state = State::unread;
            auto it = space.emplace(oldest->offset, oldest->words).first;
            if (const auto next = std::next(it); next != space.end() && it->first + it->second == next->first) it->second += next->second, space.erase(next);
            if (it != space.begin())
                if (const auto before = std::prev(it); before->first + before->second == it->first) before->second += it->second, space.erase(it);
        }
    }

    std::vector<Item> items;
    std::unordered_map<texture_pack::Name, std::uint32_t, texture_pack::NameHash> names;
    std::unordered_map<std::uint64_t, std::uint32_t> known;    // texture, palette and format as identities
    std::unordered_map<std::uint64_t, std::uint64_t> hashes;   // texture identity: hash of its bytes
    std::map<std::uint32_t, std::uint32_t> space;              // free words: offset, count
    std::vector<std::uint8_t> bytes;
    std::vector<bool> drawn;
    std::uint32_t begin = 0, capacity = 0, sent = 0;
    std::uint64_t counter = 0, frame = 0;  // a loaded snapshot moves the counter of the game back, so count here
    bool refused = false;
    texture_pack::Loader loader;
};
Pack pack;
}  // namespace replacement
