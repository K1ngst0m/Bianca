#pragma once

#include "timeline.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace bianca {

inline constexpr unsigned api_major = 1, api_minor = 13;
enum Capability : unsigned {
    scene = 1,
    dialogue = 2,
    windows = 4,
    cast = 8,
    inventory = 16,
    enemies = 32,
    geometry = 64,
    roster = 128,
    audio = 256,
    presentation = 512,
    timeOfDay = 1024,
    globalEvents = 2048,
    encounterData = 4096,
    storyData = 8192,
    fieldData = 16384,
    lineData = 32768,
    scriptData = 65536,
    rulesData = 131072,
    stageData = 262144,
    suppliesData = 524288,
    bestiaryData = 1048576,
    travelData = 2097152
};

struct Open {
    // Supply digests from verified local preparation. Both must match one edition.
    std::string_view disc, executable;
    unsigned major = api_major, minor = api_minor, required = 0;
};

enum class Scene : uint8_t { unknown, field, world, battle };
enum class Owner : uint8_t { unknown, movement, dialogue, command, service, battle };
struct Pose {
    std::array<float, 3> xyz{};
    std::array<float, 2> facing_xz{};
    bool valid{};
};

struct Actor {
    Pose pose;
    uint32_t index, model, flags, slot;
    uint64_t instance;
};

struct Item {
    uint16_t id, count;
};
struct Enemy {
    uint32_t slot, group, hp;
    std::string_view name;
};

// Strings are bounded views of edition-encoded bytes. Reveal positions are
// native text units. Decode for display after preserving the original breaks.
struct Message {
    std::string_view text;
    int16_t state{}, length{};
    float printed{};
};

struct Row {
    std::string_view text;
    uint32_t attributes;
};

struct Panel {
    uint16_t window, depth, x, y, width, height, cols;
    int16_t cursor;
    bool dim;
    std::string_view title;
    std::span<const Row> rows;
    bool selectable() const { return !dim && cursor >= 0 && size_t(cursor) < rows.size(); }
};

struct Stamp {
    uint64_t generation{}, tick{}, sequence{};
    bool operator==(const Stamp &) const = default;
};
enum class Change : uint8_t { scene, message, focus, selection, owner, stream, party };
struct Event {
    Stamp stamp;
    Change change;
};

struct View {
    Stamp stamp;
    unsigned available{};
    uint16_t pad{};
    Scene scene{};
    Owner owner{};
    std::string_view map, loading;
    uint32_t field_mask{};
    Pose player;
    Message message;
    std::span<const uint16_t> stack;
    std::span<const Panel> panels;
    std::span<const Actor> actors;
    std::span<const Item> bag;
    std::array<uint16_t, 12> items{};
    std::span<const Enemy> enemies;
    std::span<const Event> events;
    std::span<const Member> party;
    std::optional<uint32_t> gold;
    Stream music;
    std::optional<Clock> clock;
    Presentation display;
    const Panel *focus() const;
    // A focused, actionable command panel. A target list is a separate step.
    const Panel *battleCommand() const;
};

// Clients consume each delivery once. A gap or restore replaces the whole
// scene from the current view without replaying one-shot events.
enum class Delivery { snapshot, events, duplicate, stale };
class Cursor {
    Stamp last{};

  public:
    Delivery consume(const View &v) {
        const auto &now = v.stamp;
        if (!now.generation || now.generation < last.generation ||
            (now.generation == last.generation && now.tick < last.tick))
            return Delivery::stale;
        if (now == last)
            return Delivery::duplicate;
        bool next = now.generation == last.generation && now.tick == last.tick + 1;
        auto sequence = last.sequence;
        for (const auto &event : v.events) {
            ++sequence;
            next &= event.stamp == Stamp{now.generation, now.tick, sequence};
        }
        last = now;
        return next && sequence == now.sequence ? Delivery::events : Delivery::snapshot;
    }
};

// One session per simulation. The runtime invokes the adapter once per
// completed latch. Reading view() is free of side effects. Borrowed data
// expires when simulation resumes. Copy it before crossing a thread boundary.
struct Collision;
struct Encounter;
struct Story;
struct Travel;
struct WildAtlas;
struct Field;
struct Line;
struct Screen;
struct Scripts;
struct TopicHistory;
class Rules;
class Growth;
class Bestiary;
struct Recruitment;
struct Stage;
struct Merchants;
struct Supplies;
// Copy on request. A game event number has meaning only within its edition.
struct EventFlags {
    Stamp stamp{};
    std::array<uint8_t, 1280> bits{};
    std::optional<bool> test(unsigned id) const {
        if (!stamp.generation || id >= bits.size() * 8)
            return {};
        return bool(bits[id / 8] & (1u << (id % 8)));
    }
};
class Session {
  public:
    explicit Session(Open);
    ~Session();
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;
    std::string_view language() const;
    std::string_view disc() const;
    unsigned capabilities() const;
    const View &view() const;
    bool collision(Stamp current, Collision &out) const;
    std::optional<Rig> ship(Stamp current) const;
    bool screen(Stamp current, Screen &out) const;
    bool flags(Stamp current, EventFlags &out) const;
    bool encounter(Stamp current, Encounter &out) const;
    bool story(Stamp current, Story &out) const;
    bool travel(Stamp current, Travel &out) const;
    bool wild(Stamp current, WildAtlas &out) const;
    bool field(Stamp current, Field &out) const;
    bool line(Stamp current, Line &out) const;
    bool scripts(Stamp current, Scripts &out) const;
    bool topics(Stamp current, TopicHistory &out) const;
    bool recruitment(Stamp current, Recruitment &out) const;
    bool bestiary(Stamp current, Bestiary &out) const;
    bool rules(Stamp current, Rules &out) const;
    bool growth(Stamp current, unsigned character, Growth &out) const;
    bool supplies(Stamp current, Supplies &out) const;
    bool merchants(Stamp current, Merchants &out) const;
    bool stage(Stamp current, Stage &out) const;
    bool displayStage(Stamp current, Stage &out) const;
    std::optional<uint32_t> fieldFlash(Stamp current) const;
    void reset(); // mandatory on restore, even when frame numbers are adjacent

  private:
    friend struct Adapter;
    struct Impl;
    Impl *const impl;
};
} // namespace bianca
