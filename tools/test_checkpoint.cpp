// Link in place of session_probe. Use a fresh directory and no player input.
// The first ten latches exercise both checkpoint versions under one process.
#include "../engine/port.hpp"
#include "../engine/checkpoint.hpp"
#include <cstdio>
#include <filesystem>
#include <stdexcept>

namespace {
using namespace bianca;
void check(bool ok) {
    if (!ok)
        throw std::runtime_error("Checkpoint input mismatch");
}
void queue(Operation action, const char *path) {
    if (action == Operation::save)
        check(!std::filesystem::exists(path));
    check(checkpoint(action, path, [](bool, bool ok) { check(ok); }));
    check(!checkpoint(action, path, nullptr));
}
struct PadTest final : Client {
    unsigned n{};
    uint64_t generation{};
    PadTest() {
        controls = true;
        connect(this);
    }
    void step(const Session &s, const Sample &in, Reply &reply) override {
        auto t = s.view().stamp;
        auto p = in.pads[0];
        const Pad pressed{0x100, {155, 77, 112, 143}, 31, 209, false};
        constexpr auto analog = "test-pressure.state", normal = "test-normal.state";
        switch (n++) {
        case 0:
            generation = t.generation;
            check(p == Pad{});
            check(reply.submit({t, Intent::sample, pressed}) == Status::accepted);
            break;
        case 1:
            check(p == pressed);
            queue(Operation::save, analog);
            break;
        case 2:
            check(p == Pad{});
            queue(Operation::save, normal);
            break;
        case 3:
            check(p == Pad{});
            queue(Operation::restore, analog);
            break;
        case 4:
            check(t.generation > generation && p == pressed);
            generation = t.generation;
            queue(Operation::restore, normal);
            break;
        case 5:
            check(t.generation > generation && p == Pad{});
            generation = t.generation;
            queue(Operation::restore, analog);
            break;
        case 6:
            check(t.generation > generation && p == pressed);
            break;
        case 7:
            check(p == Pad{});
            std::fprintf(stderr, "Checkpoint restore passed\n");
            break;
        }
    }
} test;
} // namespace
