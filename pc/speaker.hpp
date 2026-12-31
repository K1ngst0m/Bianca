#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include "../engine/line.hpp"
#include "../engine/native.hpp"
#include "text_layout.hpp"

// Only move a credit that is present in both the current script and the
// displayed page. Never derive a name from party order, a model or a cue.
namespace speaker {
struct Header {
    std::array<uint16_t, 40> codes{};
    unsigned count{}, delimiter{}, creditRows{1};
    bool rtl{}, nativeRows{};
    std::string body, visible;
    explicit operator bool() const { return count > 0; }
};
inline Header identify(const bianca::Line &line, std::string_view visible, bool rtl) {
    using namespace bianca;
    const auto &credit = line.speaker;
    if (line.anonymous || line.key.source != Source::scenario || credit.label.empty() ||
        credit.basis == Attribution::unknown || credit.basis == Attribution::scenario ||
        credit.basis == Attribution::contact)
        return {};
    Header result;
    result.rtl = rtl;
    // This row marker of the Latin patches is a syllable on the Korean disc.
    if (visible.starts_with("\x81\x6d") && !credit.label.starts_with("\x81\x6d")) visible.remove_prefix(2);
    if (visible.starts_with("[")) visible.remove_prefix(1);
    while (!visible.empty()) {
        unsigned c = uint8_t(visible.front());
        visible.remove_prefix(1);
        if (!c || c == '\n') return {};
        if (typography::TextDecoder::lead(c)) {
            if (visible.empty()) return {};
            c = (c << 8) | uint8_t(visible.front());
            visible.remove_prefix(1);
        }
        if (c == ':' || c == 0x8146 || c == 0x8175 || c == 0xa2) {
            result.delimiter = c;
            result.body.assign(visible);
            return result;
        }
        if (c == '*' || c == 0x8196 || c == '@' || result.count == result.codes.size()) return {};
        result.codes[result.count++] = uint16_t(c);
    }
    return {};
}

inline std::mutex guard;
inline Header live;
inline Header snapshot() {
    std::lock_guard lock(guard);
    return live;
}
inline void publish(Header h) {
    std::lock_guard lock(guard);
    live = h;
}

// A colon inside a continuation can also be punctuation. Require the
// script's credit before moving a name found below the first row. Latin
// patches store ASCII in the script and full-width letters on screen.
inline bool matches(const Header &h, std::string_view name) {
    for (unsigned i = 0; i < h.count; ++i) {
        if (name.empty()) return false;
        unsigned c = uint8_t(name.front());
        name.remove_prefix(1);
        if (typography::TextDecoder::lead(c)) {
            if (name.empty()) return false;
            c = c << 8 | uint8_t(name.front());
            name.remove_prefix(1);
        }
        unsigned shown = h.codes[i];
        if (shown == c) continue;
        if (shown >= 0x8260 && shown <= 0x8279) shown = 'A' + shown - 0x8260;
        else if (shown >= 0x8281 && shown <= 0x829a) shown = 'a' + shown - 0x8281;
        else if (shown == 0x8140) shown = ' ';
        if (shown != c) return false;
    }
    return name.empty();
}

// The script can advance before the previous rows scroll away. Only
// reflow a single page. In a rolling window retain the native baselines
// and lift repeated credits for one speaker into a single stationary tab.
inline Header window(const bianca::Line &line, std::string_view text, std::string_view displayed, bool rtl) {
    auto h = identify(line, text, rtl);
    const bool same = !text.empty() && text == displayed;
    const bool fits = same && std::count(text.begin(), text.end(), '\n') < 3;
    Header rows;
    rows.rtl = rtl;
    rows.nativeRows = true;
    if (!same && (text.empty() || !displayed.ends_with(text) || !h)) return rows;
    unsigned credits = 0;
    // A continuation may occupy the first row after its own credit has
    // scrolled out. Check the remaining rows for an explicit name.
    for (unsigned i = 0; i < 3 && !displayed.empty(); ++i) {
        const auto end = displayed.find('\n');
        auto row = displayed.substr(0, end);
        if (!i && same) {
            credits = h ? 1 : 0;
        } else if (!i || displayed == text || row.starts_with('[') || row.starts_with("\x81\x6d")) {
            // The beginning of the incoming message is also a row boundary.
            // Japanese and Arabic credits need no Latin line marker.
            auto label = identify(line, row, rtl);
            // Do not give an anonymous outgoing line the next speaker's name.
            if (!same && !i && !label) return rows;
            if (label) {
                if (h && (h.codes != label.codes || h.delimiter != label.delimiter)) return rows;
                if (!h) {
                    if (!matches(label, line.speaker.label)) return rows;
                    h = std::move(label);
                }
                credits |= 1u << i;
            }
        }
        if (end == displayed.npos) break;
        displayed.remove_prefix(end + 1);
    }
    if (fits && credits <= 1) {
        h.visible = text;
        h.rtl = rtl;
        return h;
    }
    if (!credits) return rows;
    h.body.clear();
    h.creditRows = credits;
    h.nativeRows = true;
    return h;
}
inline void observe(const bianca::Session *session, const bianca::detail::Game &game) {
    Header header;
    if (session) {
        const auto &view = session->view();
        bianca::Line line;
        if (view.message.state && view.scene != bianca::Scene::battle) {
            if (!session->line(view.stamp, line)) line = {};
            header = window(line, view.message.text, game.displayedMessage(), session->language() == "ar");
        }
    }
    publish(header);
}
} // namespace speaker
