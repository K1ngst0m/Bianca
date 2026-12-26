#pragma once
// The translation calls these entry points only at the original task boundaries.
extern "C" void dq5_books(unsigned event, unsigned p) {
    if (books::enabled())
        books::session.handle(bianca::native::Task(event, p));
}
extern "C" bool dq5_tactics(unsigned pc) {
    using namespace ps2;
    using namespace field;
    if (!books::enabled() || ld32(0x7058e8) != 0x9cdaf0)
        return false;
    if (pc == 0x4e6a04) {
        bool keep = session.cue;
        session.cue = false;
        return keep;
    }
    const int depth = ld16(0x7451f8);
    if (pc == 0x4e69c8 || pc == 0x4e11b0) {
        auto w = ld32(0x745240);
        if (depth != 3 || ld16(0x7451fe) != 40 || w < 0x720000 || w > 0x740000)
            return false;
        return session.update(bianca::native::Window{w}, pc == 0x4e11b0);
    }
    // Drive the original field command handlers. Never push a task during
    // battle, dialogue, or a cutscene where the game disallows the menu.
    if (!session.until || frame_count() > session.until)
        return false;
    if (pc == 0x4dd4ec)
        return depth == 0;
    if (pc != 0x4dd638 && pc != 0x4e10d4)
        return false;
    const bool root = pc == 0x4dd638;
    if (depth != (root ? 1 : 2) || ld16(0x7451f8 + 2 * depth) != (root ? 1 : 7))
        return false;
    auto w = ld32(root ? 0x74522c : 0x745230);
    if (w < 0x720000 || w > 0x740000 || ld16(w + 0x870) != (root ? 6 : 7))
        return false;
    st16(w + 0x874, root ? 5 : 6);
    if (!root)
        session.until = 0;
    return true;
}
