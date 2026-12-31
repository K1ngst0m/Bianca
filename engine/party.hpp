#pragma once
#include "outcome.hpp"
#include <array>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bianca::party {
using Key = std::string;
using Flags = std::span<const std::string_view>;
enum class Language : unsigned { en, ja, zh, ar, es, ko };

struct Place {
    std::string_view map;
    Flags flags;
};
struct Actor {
    Key id, model, motion, portrait;
    Rewards support;
};
struct Line {
    Key id, speaker, map, flag;
    unsigned priority{};
    std::array<std::string, 6> text;
};
struct Pack {
    unsigned version = 1;
    Key id;
    std::vector<Key> dependencies;
    std::vector<Actor> actors;
    std::vector<Line> lines;
};

struct Page {
    Key id, speaker, portrait;
    std::string text; // complete logical UTF-8 for shaping before clipping
    Language language{};
    size_t visibleBytes{};
    bool complete() const { return visibleBytes == text.size(); }
    bool rtl() const { return language == Language::ar; }
};
struct Support {
    Key member;
    Rewards rule;
};

struct Binding {
    std::string disc, profile;
    unsigned slot;
    std::string log;
    bool operator==(const Binding &) const = default;
    std::string name() const;
};

class Party {
    std::map<Key, Actor> actors;
    std::map<Key, Line> lines;
    std::set<Key> members;
    std::vector<Key> log;
    std::optional<Page> current;
    Page page(const Line &, Language) const;

  public:
    // Atomic registration. References into a previous catalog expire here.
    void install(std::span<const Pack>);
    bool join(const Key &id);
    bool leave(const Key &id);
    bool active(const Key &id) const;
    // Unavailable visual IDs are cleared. The roster never depends on graphics.
    std::optional<Actor> resolve(const Key &, Flags available) const;
    std::optional<Support> battle() const;
    bool begin(Place, Language, Flags available = {});
    const Page *reading() const { return current ? &*current : nullptr; }
    void reveal(size_t characters);
    bool finish();
    void cancel() { current.reset(); }
    std::vector<Page> history(Language, Flags available = {}) const;
    std::string save(const Binding &) const;
    bool restore(const Binding &, std::string_view);
};
} // namespace bianca::party
