#pragma once
#include "typography.hpp"
#include "window_profile.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

namespace typography {
enum class Script { latin, japanese, chinese, arabic, korean };
enum class Break { none, word, continuation, hard };

// Latin bitmap capitals occupy nine of fourteen rows. Use more of the
// existing line pitch without moving the row centre or the shadow.
struct LatinBitmap {
    static constexpr float dialogue = 1.2f, command = 1.125f;
    // Eleven rows of ink including descenders, plus a shadow, must fit
    // the fixed 21-unit battle line. Leave a clear gap between stems too.
    static constexpr float battle = 21.6f / 20.25f;
    static constexpr float tracking = .85f;
    static constexpr float space(float em) { return em * 4 / 14; }
    static void scale(float factor, float &x, float &y, float &w, float &h) {
        x -= w * (factor - 1) * .5f;
        y -= h * (factor - 1) * .5f;
        w *= factor;
        h *= factor;
    }
};

// Party Chat measures its body in a 1280-wide canvas. Latin dialogue
// masks on the GS use a taller em. Match their visible ink at every size.
struct BodySize {
    static constexpr int chat = 31;
    static constexpr float latinScale = chat / 37.5f;
    // The host canvas follows viewport width. The GS uses 444 lines
    // for both layouts and compresses the wide panel to 3/4 width.
    static float scale(Script script, float requested, float sx) {
        return script == Script::latin ? requested * latinScale * (.75f / sx) : requested;
    }
};

struct FontMetrics {
    float hd{}, bitmap{};
    // Visible horizontal bounds in layout units for HD and bitmap ink.
    float left[2]{}, right[2]{};
    float at(Style font) const { return font == ds && bitmap > 0 ? bitmap : hd; }
};
struct TextStyle {
    Script script{};
    Style font{};
    float width{}, pitch{};
    bool ideographic() const { return script == Script::japanese || script == Script::chinese; }
    float space() const {
        if (script == Script::japanese) return 21.f * .92f / 2;
        if (script == Script::chinese) return 10.f;
        if (script == Script::korean) return 7.f;
        if (script == Script::latin && font == ds) return LatinBitmap::space(24.f * LatinBitmap::dialogue);
        return font == ds ? LatinBitmap::space(24.f) : 6.f;
    }
    float wordGap(const FontMetrics &previous, const FontMetrics &current) const {
        if (script != Script::japanese || !previous.right[font]) return space();
        const float bearing = previous.at(font) - previous.right[font] + current.left[font];
        return std::max(0.f, space() - bearing);
    }
};
struct LanguageRules {
    static bool opening(unsigned c) {
        return std::u32string_view(U"「『（【《〈([{¿¡“‘").find(c) != std::u32string_view::npos;
    }
    static bool closing(unsigned c) {
        return std::u32string_view(U"、。！？！，；：」』）】》〉,.!?;:)]}’”ーっゃゅょッャュョ").find(c) !=
               std::u32string_view::npos;
    }
    // The Korean disc reuses 0x8143 for a syllable. Its scripts store
    // ASCII marks, which the game expands to full-width cells on screen.
    static bool koreanStop(unsigned code) {
        if (code < 128) return code == '.' || code == ',' || code == '!' || code == '?' || code == '~';
        return code == 0x8141 || code == 0x8142 || code == 0x8144 || code == 0x8148 || code == 0x8149 ||
               code == 0x8160 || code == 0x8163 || code == 0x8176;
    }
    static bool stop(unsigned code) {
        return code == 0x8142 || code == 0x8148 || code == 0x8149 || code == 0x8163 || code == 0x8176 ||
               code == 0x8141 || code == 0x8143;
    }
};
struct WindowLayout {
    // Native menus and battle logs use fixed cursor rows. Only the
    // proportional command grid can also change its horizontal advances.
    static float commandScale() { return std::min(FontSize::factor(), 1.08f); }
    float width, height;
    float rise() const { return height * rim::name_height; }
    float inset() const { return width * rim::name_inset; }
    float margin() const { return width * rim::name_margin / 480; }
    float tag(float length) const {
        return std::clamp(std::ceil(length + 2 * margin()), width * 56 / 480, width * 424 / 480);
    }
    static int fit(float length, int room, int requested) {
        return std::max(1, std::min(requested, int(std::max(0, room) / std::max(.01f, length))));
    }
    // Finer than a native GS subpixel, independent of output scale.
    static float extent(float width) { return std::round(width * 1024.f) / 1024.f; }
    static float centered(float origin, float width, float step) { return origin + (step - width) * .5f; }
};

struct TextGlyph {
    unsigned code, source;
    FontMetrics advance;
    Break before = Break::none;
    unsigned blanks = 0;
};
using TextRun = std::vector<TextGlyph>;
struct Placement {
    float x, y, advance;
};
struct LayoutResult {
    std::vector<Placement> glyphs;
    unsigned lines{};
    bool overflow{};
    float scale = 1;
    bool fits() const { return !overflow && lines > 0 && lines <= 3; }
};

// Input bytes are edition codes. A visible character has a stable source
// offset even when whitespace is consumed or the next line is reflowed.
struct TextDecoder {
    static constexpr unsigned koreanSpace = 0x837e;
    static bool lead(unsigned c) { return (c >= 0x81 && c <= 0x9f) || (c >= 0xe0 && c <= 0xfc); }
    // A field menu anchor is a native cell index, independent of output scale.
    static int cells(std::string_view bytes) {
        int n = 0;
        for (size_t i = 0; i < bytes.size(); ++n) i += lead(uint8_t(bytes[i])) ? 2 : 1;
        return n;
    }
    template <class Measure> static TextRun page(std::string_view bytes, Script script, Measure measure) {
        TextRun run;
        unsigned spaces = 0;
        Break pending = Break::none;
        const bool korean = script == Script::korean;
        const bool cjk = script == Script::japanese || script == Script::chinese || korean;
        for (unsigned i = 0; i < bytes.size();) {
            unsigned pos = i, c = uint8_t(bytes[i++]);
            if (lead(c)) {
                if (i == bytes.size()) return {};
                c = c << 8 | uint8_t(bytes[i++]);
            }
            if (c == '\n') {
                if (pending == Break::hard) return {}; // preserve authored blank lines via native coordinates
                pending = Break::hard;
                spaces = 0;
                continue;
            }
            // The Korean patch stores its word space in a spare kana cell.
            if (c == 32 || c == 0x8140 || (script == Script::arabic && c == 0xe4c5) ||
                (korean && c == koreanSpace)) {
                ++spaces;
                if (pending == Break::none) pending = Break::word;
                continue;
            }
            if (script == Script::latin && (c == '[' || c == 0x816d) && (run.empty() || pending == Break::hard))
                continue;
            if (cjk && pending == Break::hard && spaces == 2) {
                pending = Break::continuation;
                spaces = 0;
            }
            if (run.empty() && spaces == 1 && !cjk) spaces = 0;
            auto metrics = measure(c);
            if (metrics.hd <= 0) return {};
            run.push_back({c, pos, metrics, pending, spaces});
            pending = Break::none;
            spaces = 0;
        }
        return run;
    }
};

struct ParagraphLayout {
    // Reclaim space on the opening speech line without changing the last
    // phrase, manually inserted pauses, or page boundaries. Compare measured
    // line lengths, including the typeface's word spaces, before reveal.
    static LayoutResult compose(const TextRun &run, TextStyle style, bool named) {
        LayoutResult out;
        if (run.empty()) return out;
        struct Row {
            size_t start;
            float width;
        };
        std::vector<Row> rows{{0, 0}};
        auto spacing = [&](size_t i) {
            auto &g = run[i];
            if (i && g.before == Break::word && g.blanks == 1) return style.wordGap(run[i - 1].advance, g.advance);
            return g.blanks * style.space();
        };
        for (size_t i = 0; i < run.size(); ++i) {
            auto &g = run[i];
            if (i && (g.before == Break::hard || g.before == Break::continuation)) rows.push_back({i, 0});
            rows.back().width += g.advance.at(style.font) + spacing(i);
        }
        // Korean rows break between words. Put the space back when joining.
        const bool korean = style.script == Script::korean;
        const float seam = korean ? style.space() : 0.f;
        bool join =
            named && rows.size() > 2 && (style.ideographic() || korean) &&
            run[rows[1].start].before == Break::continuation && run[rows[2].start].before == Break::continuation &&
            !(korean ? LanguageRules::koreanStop(run[rows[1].start - 1].code)
                     : LanguageRules::stop(run[rows[1].start - 1].code)) &&
            rows[0].width + seam + rows[1].width <= style.width && rows[0].width <= rows[1].width;
        out.glyphs.reserve(run.size());
        unsigned line = 0;
        float pen = 0;
        size_t start = 0, last = 0;
        for (size_t i = 0; i < run.size(); ++i) {
            auto &g = run[i];
            if (i && (g.before == Break::hard || g.before == Break::continuation)) {
                if (join && i == rows[1].start) {
                    pen += seam;
                    last = i;
                } else {
                    ++line;
                    start = last = i;
                    pen = !named && g.before == Break::continuation ? 30.f : 0.f;
                }
            }
            const float step = g.advance.at(style.font);
            // A wider face can overflow an authored row. Rewind to the last
            // whole word or safe CJK break, retaining source order for reveal.
            if (i > start) {
                const auto prev = run[i - 1].code;
                if (g.before == Break::word ||
                    (style.ideographic() && prev != 0x8175 && prev != 0x8169 && prev != 0x8177 &&
                     !LanguageRules::stop(g.code) && g.code != 0x816a && g.code != 0x8178))
                    last = i;
                if (pen + spacing(i) + step > style.width + .5f && last > start) {
                    start = last;
                    out.glyphs.resize(start);
                    ++line;
                    pen = 0;
                    i = start - 1;
                    continue;
                }
            }
            if (i != start || g.before != Break::word) pen += spacing(i);
            float x = style.script == Script::arabic ? style.width - pen - step : pen;
            out.glyphs.push_back({x, line * style.pitch, step});
            pen += step;
            out.overflow |= pen > style.width + .5f;
        }
        out.lines = line + 1;
        return out;
    }

    // Unicode panels may span multiple pages. Only split a word when it
    // exceeds a whole line. Keep punctuation on the correct side of a break.
    template <class Code, class Advance>
    static std::vector<std::pair<size_t, size_t>> wrap(size_t size, float width, bool cjk, Code code,
                                                       Advance advance) {
        std::vector<std::pair<size_t, size_t>> lines;
        for (size_t i = 0; i < size;) {
            size_t j = i, last = i;
            float sum = 0;
            while (j < size && code(j) != '\n') {
                unsigned c = code(j);
                if (c == ' ' ||
                    (cjk && j > i && !LanguageRules::opening(code(j - 1)) && !LanguageRules::closing(c)))
                    last = j;
                sum += advance(j);
                if (sum > width && j > i) {
                    if (last > i) j = last;
                    break;
                }
                ++j;
            }
            lines.emplace_back(i, j);
            i = j;
            if (i < size && code(i) == '\n') ++i;
            while (i < size && code(i) == ' ') ++i;
        }
        return lines;
    }
};

struct NameLayout {
    float width{}, fit{}, padding{};
    explicit NameLayout(float length = 0) {
        width = WindowLayout{480, 124}.tag(length);
        fit = std::min(1.f, (width - 2 * rim::name_margin) / std::max(1.f, length));
        padding = (width - length * fit) * .5f;
    }
};
struct DialoguePage {
    TextRun body, inlineText;
    Script script{};
    float sx{}, top{}, origin{};
    bool generatedBreaks{};
    // Keep the original page and reveal indices. Wrap in unscaled font
    // units first, then fit the whole page to the three available rows.
    LayoutResult layout(Style font, bool named = true, float requested = FontSize::factor()) const {
        const auto &run = named ? body : inlineText;
        if (run.empty() || script == Script::arabic || (!named && requested == 1.f)) return {};
        // While the window scrolls, the top rows can still belong to the
        // previous page. Shrinking inline Latin needs no reflow. Scale the
        // native pen instead of indexing those rows into the next sentence.
        if (!named && script == Script::latin && requested < 1.f) return {};
        TextRun joined;
        auto compose = [&](float size) {
            auto result = ParagraphLayout::compose(joined.empty() ? run : joined,
                                                   {script, font, 448 / size, 30}, named);
            result.scale = size;
            return result;
        };
        auto result = compose(requested);
        // DS English on a Japanese disc inserts line breaks for the
        // native interpreter. Only those generated breaks may be reclaimed.
        if (generatedBreaks && script == Script::latin && (requested < 1.f || !result.fits())) {
            joined = run;
            for (auto &g : joined)
                if (g.before == Break::hard) {
                    g.before = Break::word;
                    g.blanks = 1;
                }
            result = compose(requested);
        }
        if (result.fits() || requested <= 1.f) return result;
        float lo = 1.f, hi = requested;
        result = compose(lo);
        if (!result.fits()) return result;
        for (int i = 0; i < 6; ++i) {
            float mid = (lo + hi) * .5f;
            auto trial = compose(mid);
            if (trial.fits()) {
                result = std::move(trial);
                lo = mid;
            } else hi = mid;
        }
        return result;
    }
    Placement position(const Placement &g, float width, float scale = 1, bool named = true) const {
        const float advance = g.advance * scale * sx;
        float x = origin + g.x * scale * sx;
        if (script == Script::latin) x = WindowLayout::centered(x, width, advance);
        // Named Latin text switches to native rows when the next message arrives.
        // Keep their pitch even when the glyphs shrink to match Party Chat.
        const float pitch = named && script == Script::latin && scale < 1 ? 30.f : 30 + (scale - 1) * 15;
        // Use part of the tab inset to keep third-line descenders and
        // their shadows clear of the bottom rim at the largest size.
        const float drop = named ? rim::body_drop - 27 * std::max(0.f, scale - 1) : 0.f;
        return {x, top + g.y * (pitch / 30) + drop, advance};
    }
};
} // namespace typography
