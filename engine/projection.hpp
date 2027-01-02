#pragma once

// At this point X holds the camera factor and Y the vertical multiplier.
// Sample once for both axes, leaving the original camera inputs intact.
extern "C" void dq5_projection(unsigned camera, unsigned &x, unsigned &y) {
    const float percent = journey::liveZoom;
    const bool wide = ps2::g_options.widescreen && camera && ps2::dq5_camera() == camera;
    if (wide) {
        if (camera == 0x81a9a0 && x == 0x3f89fbe7) x = 0x3f4ef9da;
        else if (x == 0x3f800000) x = 0x3f400000;
    }
    if (!percent || !camera || (!wide && ps2::dq5_camera(true) != camera)) return;
    const float scale = 100.f / (100 + percent);
    x = std::bit_cast<unsigned>(std::bit_cast<float>(x) * scale);
    y = std::bit_cast<unsigned>(std::bit_cast<float>(y) * scale);
}

// Capture the finished projection on the game thread. On the render
// thread the game may already be building the following scene.
extern "C" unsigned dq5_draw_camera(float *out) {
    const auto address = ps2::dq5_camera(true);
    if (address)
        std::memcpy(out, ps2::g_ram + address, 80 * sizeof(float));
    return address;
}

extern "C" bool dq5_field_projection(float *out) {
    const unsigned address = ps2::dq5_camera(true);
    if (address != 0x81b480)
        return false;
    std::memcpy(out, ps2::g_ram + address, 80 * sizeof(float));
    if (ps2::g_options.widescreen && ps2::dq5_camera() == address)
        out[32] *= .75f;
    return true;
}

extern "C" bool dq5_in_battle() {
    return ps2::dq5_camera(true) == 0x81a9a0;
}

// Observe the existing font lookup. No guest bytes or registers are modified.
extern "C" void dq5_prompt(unsigned code, unsigned end) {
    if (end < 16 || end > 0x2000000 - 16)
        return;
    auto p = reinterpret_cast<const char *>(ps2::g_ram + end);
    prompts::recognize(code, {p - (code < 128 ? 1 : 2) - 12, 12}, {p, 16}, end >= 0x745c7e && end < 0x745e80,
                       ps2::frame_count());
}

// A painted field actor owns a distinct palette, even while both sisters
// share a native rig. Copy the live joint transforms only during that draw.
extern "C" bool dq5_resident_pose(unsigned age, float *camera, float *matrices, float *lift, bool *world) {
    using namespace bianca::detail;
    // The generated projection already contains the selected aspect in row 8.
    if (age > 2 || ps2::gs::queue::active()) return false;
    const auto view = dq5_draw_camera(camera);
    *world = view == 0x81a770;
    if (view != 0x81b480 && !(*world && age == 1)) return false;
    Memory m{{ps2::g_ram, 0x2000000}};
    // The statue shares a material with another bride's route. Its rig
    // has the adult joint count, but the head and arms precede the legs.
    const bool stone = age == 2;
    if (stone && !GuestActor::saved(m)) return false;
    const auto node = GuestEvents::drawNode(m, stone ? 58u : age ? 74u : 86u, age ? 39u : 46u,
                                             stone ? 0xb2066eb9u : age ? 0xec22502cu : 0x876f0d97u);
    if (!node) return false;
    *lift = age == 1 && !*world ? FamilyEvents::ballroomLift(m) : 0.f;
    const auto bone = m.word(node + 440);
    // The native bones have two matrices per element. The first gives
    // world pivots and the second is the animated inverse-bind product.
    static constexpr unsigned parts[3][21] = {
        {0, 4, 5, 5, 6, 6, 19, 20, 21, 13, 14, 15, 33, 34, 35, 25, 26, 27, 6, 6, 4},
        {0, 4, 19, 20, 32, 32, 27, 28, 29, 21, 22, 23, 14, 15, 16, 9, 10, 11, 32, 32, 4},
        {0, 23, 4, 11, 5, 5, 18, 19, 22, 12, 13, 16, 31, 32, 33, 24, 25, 26, 5, 5, 23}
    };
    for (unsigned j = 0; j < 21; ++j) {
        auto at = bone + parts[age][j] * 416;
        auto out = matrices + j * 16;
        std::memcpy(out, ps2::g_ram + (j == 0 ? node + 48 : at + 320), 48);
        std::memcpy(out + 12, ps2::g_ram + (j == 0 ? node + 96 : at + 304), 16);
    }
    return true;
}
