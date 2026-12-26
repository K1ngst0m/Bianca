#include "native.hpp"
#include "timeline.hpp"

namespace bianca::detail {
using Matrix = std::array<float, 16>;
template <class T> bool finite(const T &values) {
    return std::all_of(values.begin(), values.end(), [](float x) { return std::isfinite(x); });
}
unsigned party(Memory m, std::array<Member, 8> &members) {
    unsigned n = 0;
    for (unsigned i = 0; i < members.size(); ++i) {
        const auto address = m.word(0x799db0 + 4 * i);
        if (!address)
            break;
        const auto offset = address - 0x788030;
        if (offset % 0x15c || offset / 0x15c >= 256)
            return 0;
        const auto id = uint16_t(offset / 0x15c);
        for (unsigned j = 0; j < n; ++j)
            if (members[j].record == id)
                return 0;
        auto stats = m.read<std::array<uint32_t, 5>>(address + 0x148);
        auto [level, maxHp, hp, maxMp, mp] = stats;
        if (!level || level > 99 || !maxHp || maxHp > 9999 || hp > maxHp || maxMp > 9999 || mp > maxMp)
            return 0;
        members[n++] = {id,
                        m.string(address + 0x3a, 12, true),
                        level,
                        maxHp,
                        hp,
                        maxMp,
                        mp,
                        m.word(address + 0xdc),
                        m.read<std::array<uint16_t, 12>>(address + 0x108)};
    }
    return n;
}

Stream music(Memory m) {
    Stream s{};
    s.request = m.read<int32_t>(0x70424c);
    s.track = m.read<int32_t>(0x818bd0);
    s.status = m.word(0x818bf4);
    if (m.bytes[0x843aaa] == 1) {
        s.waitingFor = m.read<int32_t>(0x843aa0);
        if (s.waitingFor == 33)
            s.awaitingStart = bool(m.bytes[0x84cf27] & 0x20);
    }
    return s;
}

std::optional<Clock> clock(Memory m) {
    constexpr unsigned limits[] = {0, 120, 180, 1140, 1200, 1320, 1380, 2100, 2160};
    constexpr unsigned phases[] = {2, 0, 0, 3, 3, 1, 1, 2};
    unsigned tick = m.word(0x704a70), phase = m.word(0x70552c);
    if (tick >= 2160 || phase > 3)
        return {};
    unsigned band = 0;
    for (unsigned i = 0; i < 9; ++i) {
        if (m.word(0x6b6e70 + 20 * i) != limits[i])
            return {};
        if (tick >= limits[i])
            band = i;
    }
    return Clock{tick, Clock::Phase(phase), m.word(0x7041c8) != 0,
                 phases[band] == phase && m.word(0x705530) == phase};
}

// A position is only meaningful for the current camera owner. Do not
// project from the cached transform of a previous map.
std::optional<Camera> lens(Memory m) {
    const auto address = Game{m}.camera("1");
    if (!address)
        return {};
    auto f = m.read<std::array<float, 3>>(address + 0x190);
    auto e = m.read<std::array<float, 3>>(address + 0x1a0);
    if (!finite(f) || !finite(e))
        return {};
    float norm = f[0] * f[0] + f[1] * f[1] + f[2] * f[2];
    if (!(norm >= .98f && norm <= 1.02f))
        return {};
    return Camera{f, e};
}

// Verify the entire uniform full-screen strip. Text reuses the same
// memory. Never infer a flash from the map or script alone.
std::optional<uint32_t> fieldFlash(Memory m) {
    constexpr unsigned p = 0xa35b00;
    if (m.word(p) != 0x1000000b || m.word(p + 16) != 1 || m.word(p + 20) != 0x90264000 ||
        m.word(p + 24) != 0x1515151e || m.word(p + 32) != 0x44 || m.word(p + 40) != 0x42)
        return {};
    uint32_t rgba = 0;
    for (unsigned i = 0; i < 4; ++i) {
        auto at = p + 48 + 32 * i;
        if (m.word(at + 16) != 0x7000 + (i % 2) * 0x2000 || m.word(at + 20) != 0x7200 + (i / 2) * 0x1c00 ||
            m.word(at + 24) != 0xfe0000)
            return {};
        uint32_t color = 0;
        for (unsigned j = 0; j < 4; ++j) {
            auto value = m.word(at + 4 * j);
            if (value > (j == 3 ? 128u : 255u))
                return {};
            color |= value << (8 * j);
        }
        if (i && color != rgba)
            return {};
        rgba = color;
    }
    return rgba;
}

void scanout(Memory m, uint64_t tick, unsigned page, unsigned &front, Fade &queued, Fade &visible) {
    const auto owner = m.word(0x82d5f0), phase = m.word(0x7a2d40);
    if (page >= 512 || (owner != 0x72b880 && (owner != 0 || phase != 5))) {
        front = 512;
        queued = visible = {};
        return;
    }
    // Resolve the submitted black sprite, not the already advanced fade clock.
    constexpr unsigned packet = 0xa35cb0;
    auto word = [&](int delta) { return m.word(packet + delta); };
    const bool valid = m.word(0x7a2d30) == 0x7a2d40 && (!phase || (phase >= 4 && phase <= 6));
    const bool black = word(-48) == 0x70000009 && word(8) == 0x42 && word(0x24) == 0x30a74000 &&
                       word(0x40) == 0x7000 && word(0x44) == 0x7200 && word(0x48) == 0xfffffa &&
                       word(0x50) == 0xffff9000 && word(0x54) == 0xffff8e00 && word(0x58) == 0xfffffa &&
                       word(0) == 0x66 && word(4) <= 128;
    if (front != page)
        visible = queued;
    front = page;
    queued = {tick, {}};
    if (valid && (black || phase == 0))
        queued.amount = black ? word(4) : 0;
}

// Look only at packets allocated this tick. An unsubmitted sail has no
// known weights, even if the arena still contains a prior frame's commands.
std::optional<Rig> rig(Memory m) {
    Rig result{};
    constexpr unsigned meshes[] = {0x1062380, 0x10ac080};
    constexpr unsigned boards[] = {0xcb3f70, 0xcb7ad0, 0xcb8180};
    for (unsigned i = 0; i < 3; ++i) {
        auto a = boards[i];
        auto &board = result.boards[i];
        board = {m.word(a - 0x114), m.read<Matrix>(a)};
        if (!finite(board.transform))
            return {};
    }
    for (unsigned i = 0; i < 2; ++i) {
        auto a = 0x7b7b00 + (2 + i) * 0x3e0, node = m.word(a - 0x280);
        if (m.word(a + 0x120) != 1000 + i || node != 0x9555c0 + i * 0x260 ||
            m.word(node + 0x194) != meshes[i])
            return {};
        auto &s = result.sails[i];
        s = {1000 + i, m.word(a + 0x124), m.word(node + 0x1d4), m.read<float>(node + 0x1d0), {}};
        if (!std::isfinite(s.clock))
            return {};
    }
    const unsigned end = m.word(0xa30304) - 0x20000000;
    unsigned next = 0xaa5800;
    if (end < next || end > 0xb1b000)
        return result;
    for (unsigned link = 0xa30800; link < 0xa34800 && next < end; link += 16) {
        const auto start = m.word(link + 4), count = m.word(link + 8);
        if (next != start || !count || count > (end - start) / 16 || m.word(link + 12) != 0xa30300)
            break;
        next += ((count + 7) & ~7u) * 16;
        if (count < 0x35)
            continue;
        const unsigned limit = start + 16 * count;
        for (unsigned pc = start; pc + 48 <= limit; pc += 16) {
            if (m.word(pc) != 0x50000000 || m.word(pc + 12) != 0x11000000)
                continue;
            const auto dest = m.word(pc + 4);
            unsigned i = dest == meshes[0] + 0x9f0 ? 0 : 1;
            unsigned data = meshes[i] + 0x9c0;
            if (dest != data + 48 || m.word(data) != 0x104d50)
                continue;
            std::array<float, 4> weights{};
            for (unsigned p = pc + 32; p < limit; p += 16) {
                if (m.word(p) == 0x10000000 && m.word(p + 12) == 0x1400029e) {
                    if (finite(weights))
                        result.sails[i].weights = weights;
                    break;
                }
                if (m.word(p) != 0x50000000 || m.word(p + 8) != 0x6001c000)
                    break;
                unsigned k = 0;
                while (k < 4 && m.word(p + 4) != data + m.word(data + 0x14 + 8 * k))
                    ++k;
                if (k == 4)
                    break;
                weights[k] = m.read<float>(p + 12);
            }
        }
    }
    return result;
}
} // namespace bianca::detail
