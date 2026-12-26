#pragma once
#include "program.hpp"
#include <algorithm>
#include <cmath>

namespace bianca {
struct ScreenChange {
    enum class Kind { brighten, darken, release, waitClear, tint, retint };
    Kind kind;
    unsigned ticks{}, alpha{};
    std::array<unsigned, 3> color{};
    static std::optional<ScreenChange> read(const Instruction &i) {
        using K = Kind;
        const auto &v = i.operands;
        switch (i.opcode) {
        case 136:
            return ScreenChange{K::waitClear};
        case 146:
        case 147:
        case 148:
            if (!v[0])
                return {};
            return ScreenChange{i.opcode == 146   ? K::brighten
                                : i.opcode == 147 ? K::darken
                                                  : K::release,
                                v[0]};
        case 270:
        case 271:
            return ScreenChange{i.opcode == 270 ? K::tint : K::retint,
                                std::max(1u, v[1]),
                                std::min(128u, v[0]),
                                {v[2], v[3], v[4]}};
        default:
            return {};
        }
    }
};

// The two controllers advance independently. This is the state of the
// simulation, not a claim that a sprite has reached the front buffer.
struct Transition {
    enum class Phase { clear, toWhite, white, fromWhite, toBlack, black, fromBlack };
    Phase phase{};
    float level{}, step{};
    bool held() const { return phase == Phase::white || phase == Phase::black; }
    bool busy() const { return phase != Phase::clear; }
    bool valid() const {
        return unsigned(phase) <= 6 && level >= 0 && level <= 128 && std::isfinite(step) &&
               (!busy() || held() || (step > 0 && step <= 128));
    }
    std::optional<Transition> requested(const ScreenChange &change) const {
        using K = ScreenChange::Kind;
        using P = Phase;
        if (!valid() || !change.ticks || change.ticks > 65535)
            return {};
        auto result = *this;
        if (change.kind == K::release) {
            if (!busy() || phase == P::fromBlack || phase == P::fromWhite)
                return result;
            if (held())
                result.level = 128;
            result.phase = phase == P::toBlack || phase == P::black ? P::fromBlack : P::fromWhite;
        } else if (change.kind == K::brighten || change.kind == K::darken) {
            if (!busy())
                result.level = 0;
            result.phase = change.kind == K::brighten ? P::toWhite : P::toBlack;
        } else
            return {};
        result.step = 128.f / float(change.ticks);
        return result;
    }
    // Predict the next controller sample in the absence of another request.
    Transition next() const {
        using P = Phase;
        if (!busy() || !valid())
            return *this;
        if (held())
            return {phase, 128, step};
        const bool up = phase == P::toWhite || phase == P::toBlack;
        // Align the smaller operand with a single guard bit before
        // subtraction. Rounding after cancellation alone changes fade length.
        int exponent = std::ilogb(std::max(level, step));
        double unit = std::ldexp(1., exponent - 24);
        double delta = up ? step : std::floor(double(step) / unit) * unit;
        const double exact = double(level) + (up ? delta : -delta);
        if (exact <= 0)
            return {P::clear, 0, step};
        if (exact >= 128)
            return {phase == P::toWhite ? P::white : P::black, 128, step};
        float v = float(exact);
        if (v > exact)
            v = std::nextafter(v, 0.f);
        return {phase, v, step};
    }
};
struct Tint {
    // Opacity is stepped as a signed integer in 1/300 units. An exact
    // landing can leave a nonzero increment even though the tint is steady.
    int level{}, target{}, step{};
    std::array<unsigned, 3> color{};
    unsigned alpha() const { return unsigned(std::clamp(level, 0, 38400) / 300); }
    bool busy() const { return level != target; }
    bool valid() const {
        return level >= 0 && level <= 38400 && target >= 0 && target <= 38400 && step >= -38400 &&
               step <= 38400 && std::all_of(color.begin(), color.end(), [](unsigned v) { return v <= 255; });
    }
    Tint next() const {
        auto result = *this;
        if (!busy() || !valid())
            return result;
        result.level += step;
        if (!step || (step > 0 ? result.level > target : result.level < target)) {
            result.level = target;
            result.step = 0;
        }
        return result;
    }
    std::optional<Tint> requested(const ScreenChange &change) const {
        using K = ScreenChange::Kind;
        if ((change.kind != K::tint && change.kind != K::retint) || !valid() || change.alpha > 128 ||
            !change.ticks || change.ticks > 65535)
            return {};
        auto result = *this;
        result.target = int(change.alpha) * 300;
        result.step = (result.target - level) / int(change.ticks);
        if (change.kind == K::tint)
            result.color = change.color;
        if (!result.valid())
            return {};
        return result;
    }
};
struct Screen {
    Stamp stamp;
    std::optional<Transition> transition;
    std::optional<Tint> tint;
};
} // namespace bianca
