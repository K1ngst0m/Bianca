#pragma once
#include "program.hpp"

namespace bianca {
// The focus and the camera itself can move independently or share a
// duration. Actor-relative points are offsets from the resolved subject.
struct CameraEvent {
    using Point = std::array<float, 3>;
    enum class Kind {
        detach,
        follow,
        angles,
        orbit,
        idle,
        focus,
        eye,
        followActor,
        pair,
        focusStopped,
        eyeStopped,
        orient,
        projection,
        tilt,
        beginEye,
        beginFocus,
        eyePoint,
        focusPoint,
        startEye,
        startFocus,
        buffer
    };
    Kind kind;
    std::optional<Subject> subject{};
    std::optional<Point> eye{}, focus{};
    int duration{}, mode{}, angle{}, argument{};
    static std::optional<CameraEvent> read(const Instruction &i) {
        using K = Kind;
        auto &v = i.operands;
        CameraEvent e{K::detach};
        auto point = [&](unsigned j) -> std::optional<Point> {
            Point p{};
            for (unsigned k = 0; k < 3; k++) {
                auto f = i.scalar(j + k);
                if (!f)
                    return {};
                p[k] = *f;
            }
            return p;
        };
        switch (i.opcode) {
        case 100:
            break;
        case 101:
            e.kind = K::follow;
            e.duration = int16_t(v[0]);
            break;
        case 102:
            e.kind = K::angles;
            e.angle = int16_t(v[0]);
            e.argument = int16_t(v[1]);
            break;
        case 103:
        case 116:
            e.kind = i.opcode == 103 ? K::orbit : K::orient;
            e.angle = int16_t(v[0]);
            e.mode = v[1];
            e.argument = int16_t(v[2]);
            break;
        case 104:
        case 105:
        case 117:
            e.kind = K::idle;
            break;
        case 106:
        case 107:
        case 108:
        case 109: {
            bool relative = i.opcode == 106 || i.opcode == 108;
            if (relative)
                e.subject = Subject::decode(uint16_t(v[0]));
            e.duration = int16_t(v[relative]);
            e.mode = v[relative + 4];
            auto p = point(relative + 1);
            if (!p)
                return {};
            if (i.opcode < 108) {
                e.focus = p;
                e.kind = K::focus;
            } else {
                e.eye = p;
                e.kind = K::eye;
            }
            break;
        }
        case 110:
            e.kind = K::followActor;
            e.subject = Subject::decode(uint16_t(v[0]));
            e.duration = int16_t(v[1]);
            e.mode = v[2];
            break;
        case 111:
            e.kind = K::pair;
            e.eye = point(1);
            e.focus = point(4);
            if (!e.eye || !e.focus)
                return {};
            e.duration = int16_t(v[0]);
            e.mode = 2;
            e.argument = v[7];
            break;
        case 113:
            e.kind = K::focusStopped;
            break;
        case 115:
            e.kind = K::eyeStopped;
            break;
        case 118:
            e.kind = K::projection;
            e.mode = v[0] == 0;
            break;
        case 119:
            e.kind = K::tilt;
            e.angle = int16_t(v[0]);
            e.argument = int16_t(v[1]);
            break;
        case 277:
        case 278:
            e.kind = i.opcode == 277 ? K::beginEye : K::beginFocus;
            e.mode = v[0];
            break;
        case 279:
            e.kind = K::eyePoint;
            e.eye = point(0);
            if (!e.eye)
                return {};
            break;
        case 280:
            e.kind = K::focusPoint;
            e.focus = point(0);
            if (!e.focus)
                return {};
            break;
        case 281:
        case 282:
            e.kind = i.opcode == 281 ? K::startEye : K::startFocus;
            e.duration = int16_t(v[0]);
            break;
        case 391:
            e.kind = K::buffer;
            e.mode = v[0];
            e.argument = v[1];
            break;
        default:
            return {};
        }
        return e;
    }
};
struct FieldCurve {
    using Point = CameraEvent::Point;
    unsigned mode{}, count{};
    float progress{}, increment{};
    bool eased{};
    Point offset{};
    std::array<Point, 8> points{};
    // Inspect the controller path, including its origin. Keep the actual
    // pose for rendering: actor tracking and other constraints run later.
    std::optional<Point> at(float t) const {
        if (!count || count > points.size() || !std::isfinite(t))
            return {};
        t = std::clamp(t, 0.f, 1.f);
        if (eased)
            t = (1.f - std::cos(3.14159265358979323846f * t)) * 0.5f;
        auto q = points;
        for (unsigned n = count; n > 1; --n)
            for (unsigned j = 1; j < n; ++j)
                for (unsigned k = 0; k < 3; k++)
                    q[j - 1][k] = std::lerp(q[j - 1][k], q[j][k], t);
        for (unsigned k = 0; k < 3; k++)
            q[0][k] += offset[k];
        return q[0];
    }
};
using CameraCurve = FieldCurve;
struct FieldCamera {
    std::array<float, 3> eye{}, focus{};
    bool movingEye{}, movingFocus{};
    std::optional<CameraCurve> eyePath{}, focusPath{};
};
} // namespace bianca
