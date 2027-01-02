#pragma once
#include <atomic>
#include <cstdint>
#include <string_view>

namespace prompts {
enum Action : unsigned { cross, circle, square, triangle, left, right, count };
enum class Device { keyboard, xbox, playstation };

// SDL names that need more than one letter. The font builder reads this list.
inline unsigned key(std::string_view name) {
    if (name.size() == 1 && name[0] >= 33 && name[0] <= 126) return unsigned(name[0]);
    if ((name.size() == 2 || name.size() == 3) && name[0] == 'F') {
        unsigned n = 0;
        for (char c : name.substr(1)) {
            if (c < '0' || c > '9') return 0;
            n = 10 * n + c - '0';
        }
        if (n && n <= 24) return 200 + n;
    }
#define PROMPT_KEY(id, input, label) if (name == input) return id;
PROMPT_KEY(128, "Enter", "Enter")
PROMPT_KEY(129, "Esc", "Esc")
PROMPT_KEY(130, "Space", "Spc")
PROMPT_KEY(131, "Backspace", "Bk")
PROMPT_KEY(132, "Tab", "Tab")
PROMPT_KEY(133, "Left Shift", "LS")
PROMPT_KEY(134, "Right Shift", "RS")
PROMPT_KEY(135, "Left Ctrl", "LC")
PROMPT_KEY(136, "Right Ctrl", "RC")
PROMPT_KEY(137, "Left Alt", "LA")
PROMPT_KEY(138, "Right Alt", "RA")
PROMPT_KEY(139, "Up", "Up")
PROMPT_KEY(140, "Down", "Dn")
PROMPT_KEY(141, "Left", "Lt")
PROMPT_KEY(142, "Right", "Rt")
PROMPT_KEY(143, "Left Mouse", "M1")
PROMPT_KEY(144, "Right Mouse", "M2")
PROMPT_KEY(145, "Middle Mouse", "M3")
PROMPT_KEY(146, "Mouse X1", "M4")
PROMPT_KEY(147, "Mouse X2", "M5")
PROMPT_KEY(148, "Wheel Up", "W+")
PROMPT_KEY(149, "Wheel Down", "W-")
PROMPT_KEY(150, "Keypad Enter", "Ent")
PROMPT_KEY(151, "CapsLock", "Cap")
PROMPT_KEY(152, "Insert", "Ins")
PROMPT_KEY(153, "Delete", "Del")
PROMPT_KEY(154, "Home", "Hm")
PROMPT_KEY(155, "End", "End")
PROMPT_KEY(156, "PageUp", "PgU")
PROMPT_KEY(157, "PageDown", "PgD")
#undef PROMPT_KEY
    return 0;
}

inline std::atomic<bool> south{};
inline std::atomic<Device> current{Device::keyboard};
inline std::atomic<unsigned> keys[count]{}, mapped[count]{};
inline unsigned cap(Action action) {
    auto device = current.load(std::memory_order_relaxed);
    if (device != Device::keyboard && mapped[action]) {
        unsigned glyph = mapped[action];
        if (device == Device::xbox || glyph >= 268) return glyph;
        if (glyph == 256) return 262;
        if (glyph == 257) return 263;
        if (glyph == 259) return 264;
        return glyph == 258 ? 265 : glyph + 6;
    }
    if (device != Device::keyboard && action <= circle && south.load(std::memory_order_relaxed)) {
        const auto physical = action == circle ? cross : circle;
        return (device == Device::playstation ? 262 : 256) + physical;
    }
    switch (device) {
    case Device::keyboard: return keys[action].load(std::memory_order_relaxed);
    case Device::xbox: return 256 + action;
    default: return 0; // Native PlayStation prompts keep their authored shapes.
    }
}

// The text layout pass sees the complete run, even while letters are being
// revealed. Publish only recognized button tokens, never the player's text.
enum Hint : unsigned { inspect = count, inspectRTL, slots, hints };
inline std::atomic<uint64_t> seen[hints]{};
inline bool active(unsigned hint, uint64_t frame) {
    const auto stamp = seen[hint].load(std::memory_order_relaxed);
    return stamp && (frame + 3 >= stamp && frame <= stamp + 2);
}

inline void recognize(unsigned code, std::string_view before, std::string_view after, bool dialogue, uint64_t frame) {
    auto mark = [&](unsigned id) { seen[id].store(frame + 1, std::memory_order_relaxed); };
    if (code == 0x826b || code == 0x8271 || code == 'L' || code == 'R') {
        if (dialogue && (after.starts_with("\x82\x50") || after.starts_with("1")))
            mark(code == 0x826b || code == 'L' ? left : right);
        return;
    }
    // The English casino also spells Circle with a lowercase letter.
    if (code == 'o' || code == 0x828f) {
        if ((before.ends_with("Press\xaf") && after.starts_with("\xaf" "to\xaf")) ||
            (before.ends_with("\x82\x93\x82\x93\x81\x40") && after.starts_with("\x81\x40\x82\x94\x82\x8f")))
            mark(slots);
        return;
    }

    // Match the input noun in each edition, including the visual order
    // used by the right-to-left renderer. A bare circle or cross is not a hint.
    bool button = after.starts_with("\x83\x7b\x83\x5e\x83\x93") || after.starts_with("\x8d\x50") ||
                  after.starts_with("\x81\x40\x82\x82\x82\x95") || after.starts_with("\xaf" "button") ||
                  after.starts_with("\xaf" "Button") || after.starts_with(" button") ||
                  before.ends_with("\xe4\x6f\xe4\x6d\xe4\xc5") || after.starts_with("\xe4\xc5\xe4\x6d") ||
                  after.starts_with("\xe4\x6d") || before.ends_with("\xe4\x6f\xe4\xc5") ||
                  after.starts_with("\x83\xa8\x88\xbb") || after.starts_with("\x83\x7e\x83\xa8\x88\xbb");
    if (dialogue && code == 0x81a2) {
        if (before.ends_with("\x97\xce\x90\x46\x82\xcc\x81\x40") ||
            before.ends_with("\x8e\xdf\x90\xfa\x8a\x8f") ||
            before.ends_with("\x88\xdc\x84\x86\x89\xbe\x83\x7e")) {
            mark(inspect);
            button = true;
        }
        if (after.starts_with("\xe4\xc5\xe4\x4d\xe4\xb8\xe4\x67\xe4\x81\xe4\x6e")) {
            mark(inspectRTL);
            button = true;
        }
    }
    // Button lists in the museum and the flying castle omit the noun.
    if (dialogue) {
        const bool list = after.starts_with("\x81\x41") || after.starts_with("\x81\x40\x82\x8f\x82\x92") ||
                          before.ends_with("\x81\x40\x82\x8f\x82\x92\x81\x40") ||
                          after.starts_with("\xe4\xc5\xe4\x43\xe4\xae") ||
                          before.ends_with("\xe4\x43\xe4\xae\xe4\xc5") ||
                          after.starts_with(" \xe4\x43\xe4\xae") || before.ends_with("\xe4\x43\xe4\xae ");
        button |= list || (code == 0x817e && before.ends_with("\x82\x81\x82\x8e\x82\x84\x81\x40"));
    }
    if (!button) return;
    switch (code) {
    case 0x817e: mark(cross); break;
    case 0x819b: mark(circle); break;
    case 0x81a0: mark(square); break;
    case 0x81a2: mark(triangle); break;
    }
}
} // namespace prompts
