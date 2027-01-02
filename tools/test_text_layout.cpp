// Synthetic source offsets and fonts. Does not need an image, disc or device.
#include "../pc/text_layout.hpp"
#include "../pc/font_catalog.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <sstream>
#include <string>
using namespace typography;

static void banks() {
    auto make = [](bool packed, unsigned offset, unsigned width) {
        std::string s = packed ? "BFT2" : "BFT1";
        auto put = [&](auto value) { s.append(reinterpret_cast<const char *>(&value), sizeof(value)); };
        put(1u);
        put(1u);
        s.append(16384, char(129));
        put(FontCatalog::Entry{1, 0, 10, 0});
        if (packed) {
            put(1u);
            put(2u);
            put(FontCatalog::Grid{1, offset, 12, uint16_t(width), 2});
            s.append("\x80\x40", 2);
        }
        return std::istringstream(s);
    };
    for (bool packed : {false, true}) {
        auto stream = make(packed, 0, 2);
        FontCatalog bank;
        Mask mask{};
        assert(bank.read(stream) && bank.hd(stream, 0, mask.data()) && mask.back() == 129);
        if (packed) {
            bank.unpack(*bank.grid(1), mask.data());
            assert(mask[0] && mask.back() && !mask[127] && !mask[127 * 128]);
        } else
            assert(!bank.grid(1));
        auto truncated = std::istringstream(stream.str().substr(0, stream.str().size() - 1));
        assert(!FontCatalog{}.read(truncated));
    }
    for (unsigned width : {0, 129, 65535}) {
        auto bad = make(true, 0, width);
        assert(!FontCatalog{}.read(bad));
    }
    auto offset = make(true, ~0u, 2);
    assert(!FontCatalog{}.read(offset));
}

static void sizes() {
    static_assert(FontSize::selected("", -1) == FontSize::normal);
    static_assert(FontSize::selected("85", 3) == 0);
    static_assert(FontSize::next(0, -1) == 3 && FontSize::next(3, 1) == 0);
    static_assert(FontSize::selected("120", 1) == 3);
    DialoguePage page;
    page.script = Script::latin;
    page.sx = .75f;
    page.top = 319;
    page.origin = 89.5f;
    auto decode = [](std::string_view s) {
        return TextDecoder::page(s, Script::latin, [](unsigned) { return FontMetrics{20, 18}; });
    };
    page.body = decode("eight888 twelve123456");
    assert(page.layout(hd, true, 1).lines == 1);
    auto big = page.layout(hd, true, 1.2f);
    assert(big.fits() && big.lines == 2 && big.glyphs[8].x == 0);
    assert(big.glyphs.size() == page.body.size());
    page.inlineText = page.body;
    assert(page.layout(hd, false, 1.2f).lines == 2);
    assert(page.layout(hd, false, 1.f).glyphs.empty());
    page.body = decode("eight888 twelve123456\neight888 twelve123456\neight888 twelve123456");
    auto tight = page.layout(hd, true, 1.2f);
    assert(tight.fits() && tight.lines == 3 && tight.scale >= 1.f && tight.scale < 1.2f);
    assert(tight.glyphs.size() == page.body.size());
    for (const auto &g : tight.glyphs)
        assert((g.x + g.advance) * tight.scale <= 449);
    page.body = decode("one two\nthree four");
    assert(page.layout(ds, true, .85f).lines == 2);
    // #31: appending a message switches to scrolling at the native 30-unit pitch.
    // The second line must start at that same baseline before the scroll.
    for (float sx : {.75f, 1.f}) {
        auto fixed = page;
        fixed.sx = sx;
        for (auto font : {ds, hd}) {
            const float scale = BodySize::scale(Script::latin, 1.f, sx);
            const auto rows = fixed.layout(font, true, scale);
            assert(rows.lines == 2);
            const auto last = fixed.position(rows.glyphs.back(), 16, rows.scale);
            assert(last.y == fixed.top + 30 + rim::body_drop);
        }
    }
    page.generatedBreaks = true;
    assert(page.layout(ds, true, .85f).lines == 1);
    assert(page.layout(ds, true, 1.f).lines == 2);
    for (int i = 0; i < FontSize::count; ++i) {
        FontSize::index = i;
        assert(FontSize::pixels(100, 110) == std::min(FontSize::percent[i], 110));
        const float latin = BodySize::scale(Script::latin, FontSize::factor(), .75f);
        assert(std::abs(latin * 37.5f - BodySize::chat * FontSize::factor()) < .001f);
        assert(BodySize::scale(Script::japanese, FontSize::factor(), .75f) == FontSize::factor());
        assert(BodySize::scale(Script::latin, FontSize::factor(), 1.f) == latin * .75f);
        assert(page.layout(ds, true, latin).fits());
        assert(page.layout(ds, false, latin).glyphs.empty());
        auto line = page.layout(ds);
        assert(line.fits() && line.scale == FontSize::factor());
    }
    FontSize::index = FontSize::normal;
}
static void breaks() {
    auto rows = [](std::u32string_view text, bool cjk, int room) {
        return ParagraphLayout::wrap(
            text.size(), float(room), cjk, [&](auto i) { return text[i]; }, [](auto) { return 1.f; });
    };
    assert(rows(U"Dos palabras", false, 6).front().second == 3);
    assert(rows(U"ABCDE", false, 2).size() == 3);
    assert(rows(U"あいう。", true, 3).front().second == 2);
    assert(rows(U"开「始」", true, 2).front().second == 1);
    assert(rows(U"A\n\nB", false, 8).size() == 3);
    auto m = [](unsigned) { return FontMetrics{20, 18}; };
    auto run = TextDecoder::page("\x96\xe9\x81\x40\x82\xb1\n\x81\x40\x81\x40\x8a\x4f", Script::japanese, m);
    assert(run.size() == 3 && run[1].source == 4 && run[2].source == 11);
    assert(run[1].before == Break::word && run[2].before == Break::continuation);
    assert(TextDecoder::page("\x81", Script::japanese, m).empty());
    assert(TextDecoder::cells("A\x82\xa0 B") == 4);
    // Game editions encode accents in spare slots, not as UTF-8.
    auto latin = TextDecoder::page("Dos m\x83\x42s", Script::latin, m);
    auto hdRow = ParagraphLayout::compose(latin, {Script::latin, hd, 116, 30}, true);
    auto dsRow = ParagraphLayout::compose(latin, {Script::latin, ds, 116, 30}, true);
    assert(!hdRow.overflow && hdRow.lines == 2 && hdRow.glyphs[3].x == 0 && hdRow.glyphs[3].y == 30);
    assert(!dsRow.overflow && dsRow.lines == 1);
    // Korean syllables share codes with Japanese marks. The spare kana cell
    // 0x837e is the word space, and lines break only between words.
    auto ko = TextDecoder::page("\x81\x43\x83\x7e\x81\x6d\x81\x47\x81\x44\n\x81\x40\x81\x40\x81\x50", Script::korean, m);
    assert(ko.size() == 5 && ko[0].code == 0x8143 && ko[1].before == Break::word && ko[1].blanks == 1 &&
           ko[4].before == Break::continuation && !ko[4].blanks);
    {
        const TextStyle face{Script::korean, hd, 448, 30};
        auto row = TextDecoder::page("\x81\x43\x81\x47\n\x81\x40\x81\x40\x81\x50\x81\x50\x81\x50\n\x81\x40\x81\x40\x81\x50",
                                     Script::korean, m);
        auto joined = ParagraphLayout::compose(row, face, true);
        assert(joined.lines == 2 && joined.glyphs[2].y == 0 &&
               joined.glyphs[2].x == joined.glyphs[1].x + joined.glyphs[1].advance + face.space());
        assert(ParagraphLayout::compose(row, face, false).lines == 3);
        auto ended = TextDecoder::page("\x81\x47\x81\x44\n\x81\x40\x81\x40\x81\x50\x81\x50\x81\x50\n\x81\x40\x81\x40\x81\x50",
                                       Script::korean, m);
        assert(ParagraphLayout::compose(ended, face, true).lines == 3);
        auto narrow = TextDecoder::page("\x81\x43\x81\x47\x83\x7e\x81\x50\x81\x50\x81\x50", Script::korean, m);
        auto wrapped = ParagraphLayout::compose(narrow, {Script::korean, hd, narrow[0].advance.hd * 4, 30}, true);
        assert(wrapped.lines == 2 && wrapped.glyphs[2].x == 0 && wrapped.glyphs[2].y == 30);
    }

    auto jp = TextDecoder::page("\x96\xe9\x82\xb1\x8a\x4f\x81\x42", Script::japanese, m);
    auto kinsoku = ParagraphLayout::compose(jp, {Script::japanese, hd, 60, 30}, true);
    assert(kinsoku.glyphs[2].x == 0 && kinsoku.glyphs[3].x == 20 && !kinsoku.overflow);
    for (Style style : {hd, ds}) {
        auto r = ParagraphLayout::compose(run, {Script::japanese, style, 448, 30}, true);
        assert(r.glyphs[1].x - r.glyphs[0].advance < 10);
        assert(r.glyphs[2].x == 0 && r.glyphs[2].y == 30);
    }
}
int main() {
    banks();
    sizes();
    for (float x : {113.2f, 159.81f, 246.25f, 251.4f, 301.88f}) {
        const float width = (x + 18.f) - x;
        assert(std::round(WindowLayout::extent(width) * 3.75f) == 68);
    }
    breaks();
    unsigned n = 0;
    const auto start = std::chrono::steady_clock::now();
    for (auto script : {Script::japanese, Script::chinese, Script::latin, Script::latin, Script::arabic})
        for (Style style : {hd, ds})
            for (bool named : {false, true})
                for (bool portrait : {false, true})
                    for (float aspect : {4.f / 3, 16.f / 9, 16.f / 10})
                        for (int height : {720, 800, 1080, 1440})
                            for (int mode : {0, 1, 2}) {
                                const float scale = height / 444.f * (mode ? 222.f / 240 : 1.f);
                                const WindowLayout w{scale * 444 * aspect * .7f, 124 * scale};
                                const float room = 448 - (portrait ? 80 : 0);
                                TextRun run;
                                for (unsigned i = 0; i < 42; ++i)
                                    run.push_back({i, i, {21, 18}, i && i % 14 == 0 ? Break::hard : Break::none});
                                auto r = ParagraphLayout::compose(run, {script, style, room, 30}, named);
                                assert(!r.overflow && r.lines == 3 && r.glyphs.size() == run.size());
                                for (auto &g : r.glyphs) {
                                    assert(g.x >= 0 && g.x + g.advance <= room);
                                    assert((g.y + 12 + 23 + (named ? rim::body_drop : 0)) * scale < w.height);
                                }
                                assert(w.tag(2000) + 2 * w.inset() <= w.width);
                                ++n;
                            }
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start);
    std::printf("%u synthetic layout cases in %lld us\n", n, (long long)us.count());
}
