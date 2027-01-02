#pragma once
// The translation calls these entry points only at the original task boundaries.
extern "C" void dq5_books(unsigned event, unsigned p) {
    if (books::enabled())
        books::session.handle(bianca::native::Task(event, p));
}
extern "C" bool dq5_tactics(unsigned pc) {
    using namespace ps2;
    using namespace field;
    using bianca::native::FieldMenu;
    if (!books::enabled() || ld32(0x7058e8) != 0x9cdaf0)
        return false;
    const int depth = ld16(0x7451f8);
    // Settings was confirmed in Plan. Only the Sound command may continue
    // into the disc mixer. Leave Plan and its cursor intact underneath.
    if (pc == 0x4e10f0) {
        if (enteringSound) {
            enteringSound = false;
            return false;
        }
        if (bianca::native::fieldMenu() != FieldMenu::plan)
            return false;
        controls::canMix = true;
        request = Request::settings;
        return true;
    }
    if (pc == 0x4e11b0) {
        active = bianca::native::fieldMenu() == FieldMenu::mixer;
        return false;
    }
    // Drive the original field command handlers. Never push a task during
    // battle, dialogue, or a cutscene where the game disallows the menu.
    if (!until || frame_count() > until)
        return false;
    if (pc == 0x4dd4ec)
        return depth == 0;
    if (pc != 0x4dd638 && pc != 0x4e10d4)
        return false;
    const bool root = pc == 0x4dd638;
    if (bianca::native::fieldMenu() != (root ? FieldMenu::commands : FieldMenu::plan))
        return false;
    auto w = ld32(root ? 0x74522c : 0x745230);
    if (w < 0x720000 || w > 0x740000 || ld16(w + 0x870) != (root ? 6 : 7))
        return false;
    st16(w + 0x874, root ? 5 : 6);
    if (!root) {
        enteringSound = true;
        until = 0;
    }
    return true;
}
