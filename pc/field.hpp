#pragma once
#include "field_link.hpp"
#include "journal.hpp"

namespace field {
using namespace ps2;
// A short-lived request to walk the native command stack to the mixer.
static std::uint64_t until = 0;
static bool enteringSound = false;
static std::uint64_t resumeAt = 0;

static void reset() {
    shortcut = active = false;
    request = Request::none;
    until = resumeAt = 0;
    controls::canMix = false;
    enteringSound = false;
}
static void tick() {
    if (!books::enabled())
        return;
    using bianca::native::FieldMenu;
    const auto menu = bianca::native::fieldMenu();
    const bool parent = menu == FieldMenu::commands || menu == FieldMenu::plan;
    controls::canMix = !books::opening && (parent || game_view().exploring());
    // Wait for the disc to finish applying or rolling back the sound values.
    if (active && menu != FieldMenu::mixer) {
        active = false;
        // The task pops before its last frame is presented. Pause only
        // after the parent menu has replaced that frame on screen.
        resumeAt = frame_count() + 12;
    }
    if (resumeAt && (!parent || frame_count() >= resumeAt)) {
        resumeAt = 0;
        if (parent)
            request = Request::fromSound;
    }
    if (shortcut.exchange(false) && !active && controls::canMix && books::view().page == books::game)
        until = frame_count() + 24;
}
} // namespace field
