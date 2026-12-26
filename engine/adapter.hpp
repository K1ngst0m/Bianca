#pragma once
#include "session.hpp"

namespace bianca {
// Runtime integration only. Call between the pad latch and VBlank dispatch.
// The first input after opening an existing state is already latched.
struct Adapter {
    static const View &observe(Session &, uint64_t frame, uint16_t pad, std::span<const unsigned char> memory,
                               unsigned frontPage = 512);
};
} // namespace bianca
