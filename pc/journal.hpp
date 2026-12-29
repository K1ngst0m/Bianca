#pragma once
#include "../engine/snapshot_reader.hpp"
#include "typography.hpp"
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
inline std::atomic<bool> portraits{false};
inline std::atomic<int> mode{0}, motion{-1};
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
    bool operator==(const Letter &) const = default;
};
inline std::vector<std::array<unsigned char, 64 * 64>> masks;
inline std::unordered_map<unsigned, unsigned> glyphs;
inline std::unordered_map<unsigned, float> widths;
inline std::vector<Letter> line;
// If a page contains an original bitmap with no matching outline, save
// the complete window instead of recording only its recognized letters.
inline bool imagePage = false;
inline void useImage() {
    line.clear();
    imagePage = true;
}
inline void append(float x, float y, float w, float h, unsigned index, std::uint64_t frame) {
    if (imagePage) return;
    static std::uint64_t last = 0;
    if (last != frame) {
        line.clear();
        last = frame;
    }
    if (x >= 0 && y >= 290 && x < 512 && y < 444 && w > 0 && h > 0 && w < 64 && h < 48) {
        if (line.size() >= 384 || index >= masks.size()) useImage();
        else line.push_back({x, y, w, h, index});
    }
}
struct Photo {
    Pixels pixels;
    unsigned w = 0, h = 0;
    bool wide = true;
    std::vector<Letter> text{};
    unsigned pageId = 0;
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
struct Entry {
    Footer data{};
    Photo photo;
    bool read(const fs::path &file, bool image = true) {
        *this = {};
        std::error_code ec;
        if (!fs::is_regular_file(file, ec) || fs::is_symlink(file, ec))
            return false;
        std::ifstream in(file, std::ios::binary | std::ios::ate);
        auto end = in.tellg();
        Footer f{};
        if (end < std::streamoff(tailSize) ||
            !in.seekg(-std::streamoff(sizeof f), std::ios::end).read(reinterpret_cast<char *>(&f), sizeof f) ||
            !valid(f, end))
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
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(file, ec))) return false;
    auto bytes = fs::file_size(file, ec);
    if (ec || bytes >= (300u << 20)) return false;
    if (journal) {
        Entry e;
        if (!e.read(file, false) || !e.data.time) return false;
        bytes = e.data.bytes;
    }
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
inline bool unpack(std::vector<unsigned char> &data, std::vector<unsigned char> &card) {
    if (data.size() < tailSize)
        return false;
    Footer f{};
    std::memcpy(&f, data.data() + data.size() - sizeof f, sizeof f);
    if (!valid(f, data.size()))
        return false;
    card.assign(data.begin() + f.bytes, data.begin() + f.bytes + f.card);
    data.resize(f.bytes);
    return true;
}
} // namespace journey
