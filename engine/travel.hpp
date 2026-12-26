#pragma once
#include "program.hpp"
#include <array>
#include <string>

namespace bianca {
// Destination IDs follow the unlock flags. Menu order is a separate table.
enum class Destination {
    reinhart,
    oracleberry,
    abbey,
    portSelmi,
    ruraphen,
    kabochi,
    salabona,
    mountainInn,
    granvania,
    northChurch,
    elHeaven,
    santaRosa,
    alcapa,
    fairyVillage,
    skyCastle,
    jahanna,
    evilMountain,
    medalKing,
    museum,
    telpador
};
enum class Realm { surface, fairy, dark };

// Scripted travel is only one source of map changes. Door contacts,
// battle services and return points also request transfers at runtime.
struct TravelEvent {
    enum class Kind {
        placeLeader,
        clearPath,
        waypoint,
        followPath,
        lockControls,
        releaseControls,
        waitForArrival,
        enableExitChecks,
        disableExitChecks,
        transfer,
        keepXZ,
        resetXZ,
        keepHeight,
        resetHeight,
        setContactMode,
        resetContactMode,
        toWorld,
        arrived,
        setReturn,
        returnService,
        overrideReturn,
        locationLabel,
        rememberStop,
        setPhase,
        trailPoint,
        refreshTrail,
        placeFollowers,
        regroup
    };
    using Point = std::array<float, 3>;
    Kind kind;
    std::string map{};
    std::optional<Point> position{};
    unsigned mode{}, service{};
    static std::optional<Destination> stop(unsigned flag) {
        if (flag < 51 || flag > 70)
            return {};
        return Destination(flag - 51);
    }
    std::optional<Clock::Phase> phase() const {
        if (kind != Kind::setPhase)
            return {};
        return mode == 1   ? Clock::Phase::day
               : mode == 2 ? Clock::Phase::dusk
               : mode == 3 ? Clock::Phase::night
                           : Clock::Phase::dawn;
    }
    static std::optional<std::string> key(std::string_view source) {
        if (source.empty() || source.size() > 19)
            return {};
        std::string result;
        for (char c : source) {
            if (c >= 'A' && c <= 'Z')
                c = char(c - 'A' + 'a');
            if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_')
                return {};
            result += c;
        }
        return result;
    }
    static std::optional<TravelEvent> read(const Instruction &i) {
        using K = Kind;
        TravelEvent e{K::placeLeader};
        unsigned first = 0;
        switch (i.opcode) {
        case 38:
            return TravelEvent{K::locationLabel};
        case 70:
            break;
        case 71:
            return TravelEvent{K::clearPath};
        case 72:
            e.kind = K::waypoint;
            break;
        case 73:
            return TravelEvent{K::followPath};
        case 75:
            return TravelEvent{K::lockControls};
        case 76:
            return TravelEvent{K::releaseControls};
        case 77:
            return TravelEvent{K::waitForArrival};
        case 78:
            return TravelEvent{K::enableExitChecks};
        case 79:
            return TravelEvent{K::disableExitChecks};
        case 80:
            e.kind = K::transfer;
            break;
        case 81:
            return TravelEvent{K::keepXZ};
        case 82:
            return TravelEvent{K::resetXZ};
        case 83:
            return TravelEvent{K::keepHeight};
        case 84:
            return TravelEvent{K::resetHeight};
        case 85:
            return TravelEvent{K::setContactMode};
        case 86:
            return TravelEvent{K::resetContactMode};
        case 87:
            e.kind = K::toWorld;
            e.map = "world";
            break;
        case 93:
            return TravelEvent{K::arrived};
        case 120:
        case 330:
            e.kind = i.opcode == 120 ? K::setReturn : K::overrideReturn;
            if (i.literal.size() > 11)
                return {};
            first = 1;
            e.mode = i.operands[4];
            e.service = i.operands[5];
            break;
        case 121:
            return TravelEvent{K::rememberStop, {}, {}, std::max(51u, i.operands[0])};
        case 139:
            return TravelEvent{K::setPhase, {}, {}, i.operands[0]};
        case 240:
            return TravelEvent{K::placeFollowers, {}, {}, i.operands[0]};
        case 241:
            e.kind = K::trailPoint;
            e.mode = i.operands[0];
            if (e.mode >= 64)
                return {};
            first = 1;
            break;
        case 242:
            return TravelEvent{K::refreshTrail};
        case 248:
            return TravelEvent{K::regroup};
        case 122:
            if (!i.literal.empty() && i.literal != "-")
                return {};
            return TravelEvent{K::returnService, {}, {}, 0, i.operands[1]};
        default:
            return {};
        }
        if (i.opcode == 80 || (first && !i.literal.empty())) {
            auto name = key(i.literal);
            if (!name)
                return {};
            e.map = *name;
        }
        auto &p = e.position.emplace();
        for (unsigned j = 0; j < p.size(); ++j) {
            auto x = i.scalar(j + first);
            if (!x || !std::isfinite(*x))
                return {};
            p[j] = *x;
        }
        return e;
    }
};
struct Itinerary {
    using Point = TravelEvent::Point;
    std::array<Point, 16> path{};
    unsigned count{}, index{};
    bool world{};
    bool running{}, controlReleased{}, exitChecks{};
    bool keepXZ{}, keepHeight{}, contactMode{};
    std::optional<Point> pending;
    const Point *next() const {
        return running && index < count && count <= path.size() ? &path[index] : nullptr;
    }
    // Overflow replaces the final point. Completing a route leaves
    // the old points in memory until the next explicit clear.
    // On the world map the field controller stores axial distance,
    // signed angle and radius. This projects the script coordinates for
    // inspection. The sampled path retains the exact native values.
    static Point worldPoint(Point p) {
        auto angle = std::atan2(p[2], p[1]);
        return {p[0], angle, std::hypot(p[1], p[2])};
    }
    bool plan(const TravelEvent &e) {
        using K = TravelEvent::Kind;
        switch (e.kind) {
        case K::clearPath:
            count = index = 0;
            running = false;
            break;
        case K::waypoint:
            if (!e.position || count > path.size())
                return false;
            if (count == path.size())
                --count;
            path[count++] = world ? worldPoint(*e.position) : *e.position;
            break;
        case K::followPath:
            running = true;
            break;
        default:
            return false;
        }
        return true;
    }
};

// The follow algorithm samples a history of the leader's position.
// Scripted scenes can seed individual breadcrumbs. A breadcrumb is not
// an actor location. Spacing, terrain and the wagon can change the result.
struct PartyTrail {
    using Point = TravelEvent::Point;
    std::array<Point, 64> history{};
    std::array<Point, 8> followers{};
    unsigned partySize{};
    std::optional<Point> target(unsigned rank) const {
        if (!rank || rank >= partySize || rank > followers.size())
            return {};
        return followers[rank - 1];
    }
    bool seed(const TravelEvent &e) {
        if (e.kind != TravelEvent::Kind::trailPoint || e.mode >= history.size() || !e.position)
            return false;
        history[e.mode] = *e.position;
        return true;
    }
};
struct Travel {
    struct Stop {
        Destination id;
        std::string name;
        bool unlocked;
        constexpr Flag flag() const { return {uint16_t(51 + unsigned(id))}; }
    };
    struct Pin {
        unsigned id;
        std::string pattern;
        int x, y, icon;
        bool discovered;
        constexpr Flag flag() const { return {uint16_t(9999 + id)}; }
        static constexpr std::optional<unsigned> fromFlag(unsigned bit) {
            if ((bit >= 10000 && bit <= 10055) || (bit >= 10070 && bit <= 10074) ||
                (bit >= 10080 && bit <= 10084))
                return bit - 9999;
            return {};
        }
        constexpr Realm realm() const {
            return id >= 81 ? Realm::dark : id >= 71 ? Realm::fairy : Realm::surface;
        }
        bool matches(std::string_view map) const { return !pattern.empty() && map.find(pattern) != map.npos; }
    };
    Stamp stamp;
    std::optional<Itinerary> leader;
    std::optional<PartyTrail> trail;
    std::optional<Destination> remembered;
    std::optional<TravelEvent> regular, once;
    std::optional<bool> useOverride;
    const TravelEvent *returnPoint() const {
        if (!useOverride || !stamp.generation)
            return nullptr;
        const auto &p = *useOverride ? once : regular;
        return p ? &*p : nullptr;
    }
    std::array<Stop, 20> menu{};
    std::array<Pin, 66> pins{};
    std::array<std::array<uint8_t, 32>, 3> explored{};
    const Stop *stop(Destination id) const {
        if (stamp.generation)
            for (auto &s : menu)
                if (s.id == id)
                    return &s;
        return nullptr;
    }
    // Logical 16 by 16 banks, including cells outside the drawn map.
    std::optional<bool> revealed(Realm region, unsigned column, unsigned row) const {
        if (!stamp.generation || unsigned(region) >= explored.size() || row >= 16 || column >= 16)
            return {};
        unsigned cell = row * 16 + column;
        return bool(explored[unsigned(region)][cell / 8] & (1u << (cell % 8)));
    }
};
} // namespace bianca
