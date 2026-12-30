#pragma once
#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include "../engine/line.hpp"
#include "text_layout.hpp"

// Only move a credit that is present in both the current script and the
// displayed page. Never derive a name from party order, a model or a cue.
namespace speaker {
struct Header {
    std::array<uint16_t, 40> codes{};
    unsigned count{}, delimiter{};
    bool rtl{};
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
    if (visible.starts_with("\x81\x6d")) visible.remove_prefix(2);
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
inline void observe(const bianca::Session *session) {
    Header header;
    if (session) {
        const auto &view = session->view();
        bianca::Line line;
        if (view.message.state && view.scene != bianca::Scene::battle) {
            if (session->line(view.stamp, line))
                header = identify(line, view.message.text, session->language() == "ar");
            header.visible = view.message.text;
            header.rtl = session->language() == "ar";
        }
    }
    publish(header);
}
} // namespace speaker
