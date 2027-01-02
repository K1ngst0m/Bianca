#pragma once
#include "../engine/snapshot_reader.hpp"
#include "text_layout.hpp"
#include <memory>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>
#include <unordered_map>

// The simulation publishes requests. Only the presenting thread reads the
// display buffer. No pointers into the game or the GPU survive a frame.
namespace journey {
using Pixel = std::uint32_t;
using Pixels = std::vector<Pixel>;
namespace fs = std::filesystem;
// The last session is independent of both the autosave ring and F5.
constexpr int manual = 5, lastSession = manual + 3, slots = lastSession + 1, width = 480, height = 270;
inline std::atomic<bool> restoring{}, splice{};
inline std::atomic<bool> playing{}, automatic{true}, hurry{}, talking{};
inline constexpr int zoomStep = 5, zoomMin = -50, zoomMax = 100;
static_assert(zoomMin > -100 && zoomMin % zoomStep == 0 && zoomMax % zoomStep == 0);
inline std::atomic<int> cameraZoom{};
// The saved setting is the return point. Advance on game ticks so uneven input polling cannot change the speed.
struct LiveZoom {
    float value = 0, target = 0;
    void advance(float seconds, float axis, float wheel, bool reset, int preset) {
        const auto limit = [](float v) { return std::clamp(v, float(zoomMin), float(zoomMax)); };
        const float dt = std::clamp(seconds, 0.f, .05f);
        if (reset) target = float(preset);
        else if (axis != 0) target = limit(value + axis * 60.f * dt);
        else if (wheel != 0) target = limit(target - wheel * zoomStep);
        const float travel = 120.f * dt;
        value += std::clamp(target - value, -travel, travel);
    }
};
inline std::atomic<float> zoomAxis{}, zoomWheelSteps{};
enum class LensRequest { none, preset, reset, stop };
inline std::atomic<LensRequest> zoomRequest{};
inline float liveZoom{}; // game thread only
inline void setCameraZoom(int percent) {
    cameraZoom = percent;
    zoomRequest = LensRequest::preset;
}
inline void tickZoom() {
    static LiveZoom lens;
    const auto request = zoomRequest.exchange(LensRequest::none);
    const float wheel = zoomWheelSteps.exchange(0);
    if (request == LensRequest::preset)
        lens.target = lens.value = float(cameraZoom);
    else if (request == LensRequest::stop)
        lens.target = lens.value;
    else
        lens.advance(1.f / 60.f, zoomAxis, wheel, request == LensRequest::reset, cameraZoom);
    liveZoom = lens.value;
}
inline int nextZoom(int percent, int step) {
    const int next = percent + step * zoomStep;
    return next < zoomMin ? zoomMax : next > zoomMax ? zoomMin : next;
}
inline std::atomic<bool> portraits{false}, speakerBox{false}, battlePortraits{}, portraitFrame{}, itemIcons{};
// Preserve the original 0/1 preference values for 30 and 60 Hz.
inline constexpr int frameRates[]{30, 60, 90, 120, 144, 165, 240, 0};
inline constexpr int rateCount = std::size(frameRates);
inline std::string rateName(int index) {
    if (index < 0 || index >= rateCount) index = 1;
    return frameRates[index] ? std::to_string(frameRates[index]) : "Unlimited";
}
inline int rateIndex(std::string_view value) {
    if (value == "unlimited") return rateCount - 1;
    for (int i = 0; i < rateCount - 1; ++i)
        if (rateName(i) == value) return i;
    return 1;
}
// HD textures are wanted, and the player found a pack to take them from.
inline std::atomic<bool> textures{true}, texturePack{false};
inline std::atomic<int> mode{0}, motion{-1};
inline std::atomic<unsigned> gamescopeHz{}; // zero outside Deck Game Mode
inline bool custom = false;
inline std::atomic<unsigned> rate{1}, sharp{1};
inline std::atomic<int> requested{-1}, confirmedCard{-1};
enum class Exit { idle, window, menu };
inline std::atomic<Exit> closing{Exit::idle};
inline std::atomic<bool> inAdventure{};
inline std::atomic<unsigned> pageRequest{}, photoRequest{}, resetPages{}, livePage{};
// Store glyph placement in the original display coordinate system. The
// history viewer can redraw it against the current field with no scene crop.
struct Letter {
    float x, y, w, h;
    unsigned mask;
    // Store the original line and an optional placement for the attached tab.
    float tabX{}, tabY{}, tabW{}, tabH{}, tabSpan{};
    unsigned logical = ~0u;
    // Native rows cannot be reconstructed from strings alone. Keep the
    // displacement calculated by the other face's pen for inline playback.
    typography::Style captured{};
    float otherDx{}, otherSpan{}, otherTabX{}, otherTabY{}, otherTabW{};
    float bitmapScale = 1.f;
    unsigned inlineLogical = ~0u;
    bool name = false;
    // Native lines without a decoded script (including battle messages)
    // already have a visual order. Store their original horizontal range.
    float anchor{}, extent{};
    bool battle = false;
    static float nameScale(float requested) { return std::min(requested, 1.1f); }
    static float resizedSpan(float span, float sx, float requested) {
        if (!span || requested == 1.f) return span;
        const float padding = 2 * rim::name_margin;
        const float width = std::abs(span) / sx;
        const float fitted = std::clamp((width - padding) * nameScale(requested) + padding, 56.f, 424.f);
        return std::copysign(std::ceil(fitted) * sx, span);
    }
    // Reuse unscaled positions in F10. Size changes never accumulate.
    void resize(const typography::DialoguePage *page, const typography::LayoutResult &layout,
                bool named, float requested, float shadow = 0) {
        if (requested == 1.f || !w) return;
        const unsigned n = named ? logical : inlineLogical;
        if (named && name && page) {
            const float sx = page->sx;
            const float span = resizedSpan(tabSpan, sx, requested);
            const float direction = span < 0 ? -1.f : 1.f;
            const float edge = 256 - direction * (240 - rim::name_offset) * sx;
            const float dx = x + w / 2 - edge - tabSpan / 2 - shadow * sx;
            const float factor = nameScale(requested);
            const float horizontal = std::min(factor, (std::abs(span) - 2 * rim::name_margin * sx) /
                                                         (std::abs(tabSpan) - 2 * rim::name_margin * sx));
            w *= horizontal;
            x = edge + span / 2 + dx * horizontal - w / 2 + shadow * sx;
            y += h * (1 - factor) / 2;
            h *= factor;
        } else if (page && layout.fits() && n < layout.glyphs.size()) {
            const float scale = layout.scale;
            const float shift = (1 - scale) * .5f;
            auto pos = page->position(layout.glyphs[n], w, scale, named);
            x = pos.x + shadow * page->sx + (page->script == typography::Script::latin ? w * shift : 0);
            y = pos.y + shadow + h * shift;
            w *= scale;
            h *= scale;
        } else if (extent) {
            // Grow into the window insets evenly. Never squeeze the last
            // word more than the first, or break a joined Arabic run.
            const float horizontal = std::min(requested, battle ? 1.04f : 1.02f);
            // Scrolling Latin rows must scale around the same text origin
            // as the composed page, including the shadow's offset.
            const bool latinBody = named && page && page->script == typography::Script::latin && !battle;
            const float origin = latinBody ? page->origin + shadow * page->sx
                                           : anchor + (horizontal > 1.f ? extent / 2 : 0.f);
            x = origin + (x - origin) * horizontal;
            w *= horizontal;
            const float vertical = std::min(requested, battle ? 1.1f : 1.15f);
            y += h * (1 - vertical) * .5f;
            h *= vertical;
        }
    }
    void replay(typography::Style font) {
        if (font == captured) return;
        x += otherDx;
        if (otherSpan) tabSpan = otherSpan;
        if (otherTabW) {
            tabX = otherTabX;
            tabY = otherTabY;
            tabW = otherTabW;
        }
    }
    bool operator==(const Letter &) const = default;
};
using Mask = std::array<unsigned char, 64 * 64>;
inline std::vector<Mask> masks;
inline std::unordered_map<unsigned, Mask> alternates;
inline const Mask &letterMask(unsigned index) {
    if (typography::style == typography::ds) {
        auto it = alternates.find(index);
        if (it != alternates.end()) return it->second;
    }
    return masks[index];
}
inline std::unordered_map<unsigned, unsigned> glyphs;
inline std::unordered_map<unsigned, float> widths;
inline std::vector<Letter> line;
inline std::shared_ptr<const typography::DialoguePage> paragraph{}, recorded{};
// If a page contains an original bitmap with no matching outline, save
// the complete window instead of recording only its recognized letters.
inline bool imagePage = false;
inline void useImage() {
    line.clear();
    imagePage = true;
}
inline void append(Letter glyph, std::uint64_t frame) {
    const auto x = glyph.x, y = glyph.y, w = glyph.w, h = glyph.h;
    if (imagePage) return;
    static std::uint64_t last = 0;
    if (last != frame) {
        line.clear();
        recorded = paragraph;
        last = frame;
    }
    if (x >= 0 && y >= 290 && x < 512 && y < 444 && w > 0 && h > 0 && w < 64 && h < 48) {
        if (line.size() >= 384 || glyph.mask >= masks.size())
            useImage();
        else
            line.push_back(glyph);
    }
}
inline void append(float x, float y, float w, float h, unsigned index, std::uint64_t frame) {
    append({x, y, w, h, index}, frame);
}
struct Photo {
    Pixels pixels;
    unsigned w = 0, h = 0;
    bool wide = true;
    std::vector<Letter> text{};
    unsigned pageId = 0;
    std::shared_ptr<const typography::DialoguePage> paragraph{};
};
inline std::mutex lock;
inline Photo latest;
inline std::deque<Photo> pages;
inline unsigned photoId = 0;
inline void collect(unsigned id, unsigned page, const Pixels &source, unsigned w, unsigned h, bool wide) {
    if ((id || line.empty()) && (w < 64 || h < 64 || source.size() < size_t(w) * h))
        return;
    std::lock_guard guard(lock);
    if (id) {
        latest = {Pixels(width * height), width, height, wide};
        for (unsigned y = 0; y < height; y++)
            for (unsigned x = 0; x < width; x++)
                latest.pixels[y * width + x] = source[(y * h / height) * w + x * w / width];
        photoId = id;
    }
    if (page) {
        imagePage = false;
        // Retain only the message window, never a copy of the entire scene.
        unsigned top = h * 306 / 444, bottom = h * 433 / 444;
        if (line.empty())
            pages.push_front({Pixels(source.begin() + top * w, source.begin() + bottom * w), w, bottom - top, wide});
        else {
            pages.push_front({{}, 512, 127, wide, line});
            pages.front().paragraph = recorded;
            line.clear();
        }
        pages.front().pageId = page;
        if (pages.size() > 32)
            pages.pop_back();
    }
}

// Each slot is one atomic replacement. A power loss cannot pair an older
// state with a newer card or preview. Keep the footer fixed and bounded.
struct Footer {
    std::uint64_t time, bytes, card;
    std::uint32_t signature, wide;
    char location[24], name[64];
};
static_assert(sizeof(Footer) == 120);
constexpr std::uint32_t format = 0x314a5144;
constexpr size_t tailSize = sizeof(Footer) + width * height * sizeof(Pixel);
inline fs::path path(const fs::path &dir, int n) {
    return dir / ("journal-" + std::to_string(n + 1) + ".slot");
}
inline bool valid(const Footer &f, std::uint64_t size) {
    return f.signature == format && f.bytes && f.bytes < (256u << 20) && f.card < (32u << 20) &&
           size == f.bytes + f.card + tailSize && f.location[23] == 0 && f.name[63] == 0 && f.wide < 2;
}
inline bool openSlot(const fs::path &file, std::ifstream &in, Footer &f) {
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(file, ec))) return false;
    in.open(file, std::ios::binary | std::ios::ate);
    const auto end = in.tellg();
    return end >= std::streamoff(tailSize) &&
           in.seekg(-std::streamoff(sizeof f), std::ios::end).read(reinterpret_cast<char *>(&f), sizeof f) &&
           valid(f, end);
}
struct Entry {
    Footer data{};
    Photo photo;
    bool read(const fs::path &file, bool image = true, bool verify = false) {
        *this = {};
        std::ifstream in;
        Footer f{};
        if (!openSlot(file, in, f) || (verify && (!f.time || !snapshot_reader::readable(in, f.bytes))))
            return false;
        if (image) {
            photo = {Pixels(width * height), width, height, bool(f.wide)};
            if (!in.seekg(-std::streamoff(tailSize), std::ios::end)
                     .read(reinterpret_cast<char *>(photo.pixels.data()), width * height * 4))
                return false;
            if (std::all_of(photo.pixels.begin(), photo.pixels.end(), [](Pixel p) { return p == 0; }))
                photo.pixels.clear();
        }
        data = f;
        return true;
    }
};
// Match the windowed machine reader, including legacy saves without pad
// pressure. CPU-only checkpoints use a different format. Never deserialize
// a machine or change the live card just to enumerate the library.
inline bool readable(const fs::path &file, bool journal) {
    if (journal) return Entry{}.read(file, false, true);
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(file, ec))) return false;
    auto bytes = fs::file_size(file, ec);
    if (ec || bytes >= (300u << 20)) return false;
    return snapshot_reader::readable(file, bytes);
}
inline bool occupied(const fs::path &file) {
    std::error_code ec;
    return fs::symlink_status(file, ec).type() != fs::file_type::not_found;
}
template<class Eligible>
inline int oldest(const fs::path &dir, Eligible usable) {
    int n = -1;
    std::uint64_t t = UINT64_MAX;
    for (int i = manual; i < lastSession; i++) {
        if (!usable(path(dir, i)))
            continue;
        Entry e;
        if (!e.read(path(dir, i), false))
            return i;
        if (e.data.time < t) {
            n = i;
            t = e.data.time;
        }
    }
    return n;
}
inline int oldest(const fs::path &dir) {
    return oldest(dir, [](const auto &) { return true; });
}
inline bool unpack(std::span<const std::uint8_t> &data, std::span<const std::uint8_t> &card) {
    if (data.size() < tailSize)
        return false;
    Footer f{};
    std::memcpy(&f, data.data() + data.size() - sizeof f, sizeof f);
    if (!valid(f, data.size()))
        return false;
    card = data.subspan(f.bytes, f.card);
    data = data.first(f.bytes);
    return true;
}
} // namespace journey
