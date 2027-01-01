// c++ -std=c++20 -O2 tools/test_journal.cpp -o test_journal
// No disc, device or display needed.
#include "../pc/journal.hpp"
#include "../pc/music.hpp"
#include <cassert>

static void slots() {
    using namespace journey;
    auto dir = fs::temp_directory_path() /
               ("bianca-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(dir));
    // Closing a session cannot consume a rotation or a manual slot.
    static_assert(manual == 5 && lastSession == 8 && journey::slots == 9);
    assert(path(dir, lastSession).filename() == "journal-9.slot");
    std::ofstream(path(dir, lastSession)) << "preserve";
    for (int i = 0; i < 8; ++i) {
        const int target = oldest(dir);
        assert(target == manual + i % 3);
        Footer f{};
        f.signature = format;
        f.bytes = 2;
        f.card = 1;
        f.time = i + 1;
        std::vector<unsigned char> data(3 + tailSize);
        data[0] = 3;
        data[2] = 17;
        data[3] = 21;
        std::memcpy(data.data() + data.size() - sizeof f, &f, sizeof f);
        auto file = path(dir, target);
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char *>(data.data()), data.size());
        Entry e;
        assert(e.read(file) && e.photo.pixels.at(0) == 21 && e.data.time == f.time);
        assert(!e.read(file, true, true) && !e.data.time); // invalid machine envelope
        std::ifstream in;
        Footer header{};
        snapshot_reader::Buffer input;
        assert(openSlot(file, in, header) && input.read(in));
        std::span<const std::uint8_t> card;
        auto broken = input.bytes.first(input.bytes.size() - 1);
        assert(!unpack(broken, card));
        assert(unpack(input.bytes, card) && card.size() == 1 && card[0] == 17);
        assert(input.bytes.size() == 2 && input.bytes[0] == 3 && card.data() == input.bytes.data() + 2);
        // An incomplete read must not publish partially filled storage
        // or leave the previous snapshot available to the loader.
        assert(in.seekg(1, std::ios::end));
        assert(!input.read(in) && input.bytes.empty());
        in.clear();
        assert(in.seekg((512u << 20) + 1));
        assert(!input.read(in) && input.bytes.empty());
        assert(!valid(f, f.bytes + tailSize));
        f.name[63] = 'x';
        assert(!valid(f, 3 + tailSize));
    }
    for (int i = 0; i < manual; ++i)
        assert(!fs::exists(path(dir, i)));
    assert(fs::file_size(path(dir, lastSession)) == 8);
    fs::remove_all(dir);
    Pixels src(512 * 444, 42);
    for (unsigned i = 0; i < 37; ++i) {
        line = {{float(i), 320.f, 20.f, 20.f, 0}};
        collect(0, i + 1, {}, 0, 0, true);
    }
    assert(pages.size() == 32 && pages.front().text.front().x == 36 && pages.back().text.front().x == 5);
    collect(1, 0, src, 512, 444, false);
    assert(!latest.wide && latest.pixels.size() == width * height && latest.pixels.back() == 42);
}

static void pitch() {
    music::Effects fx;
    int quiet[32][2]{}, voice[32][2]{};
    std::int16_t out[64];
    // A stereo ramp must come out in source order, with no skipped or
    // averaged samples. Only the number of host frames per tick changes.
    for (unsigned rate = 1; rate <= 8; ++rate) {
        fx.reset();
        fx.begin(rate);
        int emitted = 0;
        for (unsigned k = 0; k < 100 * rate; ++k) {
            for (int j = 0; j < 32; ++j) {
                voice[j][0] = k * 32 + j;
                voice[j][1] = -voice[j][0];
            }
            fx.voice(0, k == 0, quiet, voice, 32768, 32768);
            auto n = fx.render(out);
            assert(n <= 32);
            for (unsigned i = 0; i < n; ++i, ++emitted)
                assert(out[i * 2] == emitted && out[i * 2 + 1] == -emitted);
        }
        assert(emitted == 3200);
    }
    fx.reset();
    assert(!fx.busy());
}
// #31: before scrolling starts, switching to native rows must leave
// the second line and its shadow exactly where the composed page put them.
static void scrollTransition() {
    using namespace typography;
    DialoguePage page;
    page.script = Script::latin;
    page.top = 319;
    page.body = TextDecoder::page("One\nTwo", page.script, [](unsigned) { return FontMetrics{16, 18}; });
    for (float sx : {.75f, 1.f}) {
        page.sx = sx;
        page.origin = 256 - 222 * sx;
        for (auto font : {ds, hd}) {
            const float size = BodySize::scale(page.script, 1.f, sx);
            const auto layout = page.layout(font, true, size);
            assert(layout.lines == 2);
            for (float shadow : {0.f, 2.f}) {
                const float width = 24 * sx;
                const float pen = page.origin + shadow * sx;
                const float advance = layout.glyphs[3].advance * sx;
                const float x = WindowLayout::centered(pen, width, advance);
                journey::Letter native{x, page.top + 30 + rim::body_drop + shadow, width, 27, 0};
                native.anchor = 256 - 224 * sx;
                native.extent = 448 * sx;
                auto composed = native;
                composed.logical = 3;
                composed.resize(&page, layout, true, size, shadow);
                native.resize(&page, {}, true, size, shadow);
                assert(std::abs(native.x - composed.x) < .001f);
                assert(std::abs(native.y - composed.y) < .001f);
            }
        }
    }
}

int main() {
    scrollTransition();
    journey::Letter name{12,30,20,20,1};
    name.otherDx = 3;
    name.otherTabX = 36;
    name.otherTabY = 1;
    name.otherTabW = 16;
    name.otherSpan = 93;
    name.replay(typography::hd);
    assert(name.x == 12 && !name.tabSpan);
    name.replay(typography::ds);
    assert(name.x == 15 && name.tabSpan == 93 && name.tabX == 36 && name.tabW == 16);
    {
        using namespace journey;
        masks.resize(1);
        for (unsigned frame = 1; frame <= 36; frame++) {
            append(20, 320, 16, 22, 0, frame);
            if (frame % 2) {
                append(36, 320, 16, 22, 99, frame);
                append(52, 320, 16, 22, 0, frame);
                assert(line.empty());
            }
            collect(0, frame, Pixels(128 * 96, 255), 128, 96, true);
            assert(pages.front().pageId == frame);
            assert(pages.front().text.size() == (frame % 2 ? 0 : 1));
            assert(pages.front().pixels.empty() == (frame % 2 == 0));
        }
        assert(pages.size() == 32);
        const auto index = pages.front().text.front().mask;
        typography::style = typography::ds;
        assert(&letterMask(index) == &masks[index]);
        alternates[index][0] = 127;
        assert(letterMask(index)[0] == 127);
        typography::style = typography::hd;
        assert(&letterMask(index) == &masks[index]);
        alternates.clear();
        pages.clear();
        masks.clear();
    }
    for (unsigned speed = 1; speed <= 8; ++speed) {
        // Device-paced play still uses the 40–80 ms feedback band.
        assert(music::effectRate(speed, 0) == 1);
        assert(music::effectRate(speed, 40) == 1);
        assert(music::effectRate(speed, 80) == speed);
        // The clock-paced host primes one 1024-sample callback above
        // its 100 ms target. Recover by one callback below that target.
        constexpr double target = 100., block = 1024. / 48.;
        const auto rateAt = [speed](double ms) { return music::effectRate(speed, ms, target, block); };
        assert(rateAt(target - block) == 1);
        // Test both sides of the half-rate tie without relying on its
        // floating-point representation for odd divisors.
        assert(rateAt(target - block / 2 - .01) == std::max(1u, speed / 2));
        assert(rateAt(target - block / 2 + .01) == (speed + 1) / 2);
        assert(rateAt(target) == speed);
        for (int ms = 1; ms <= 128; ++ms) {
            auto rate = music::effectRate(speed, ms);
            assert(rate >= music::effectRate(speed, ms - 1) && rate <= speed);
            assert(rateAt(ms) >= rateAt(ms - 1) && rateAt(ms) <= speed);
        }
    }
    slots();
    pitch();
}
