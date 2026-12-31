#include "party.hpp"
#include <algorithm>
#include <charconv>
#include <stdexcept>

namespace bianca::party {
namespace {

bool token(std::string_view s) {
    return !s.empty() && s.size() <= 48 &&
           s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") == s.npos;
}
bool qualified(std::string_view s) {
    auto i = s.find('.');
    return i != s.npos && token(s.substr(0, i)) && token(s.substr(i + 1));
}
bool digest(std::string_view s) {
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == s.npos;
}
bool has(Flags flags, std::string_view key) {
    return std::find(flags.begin(), flags.end(), key) != flags.end();
}
void require(bool ok) {
    if (!ok)
        throw std::invalid_argument("Invalid party data or unresolved dependency");
}
uint32_t next(std::string_view s, size_t &i) {
    unsigned c = static_cast<unsigned char>(s.at(i++));
    if (c < 128)
        return c;
    require(c >= 0xc2 && c <= 0xf4);
    unsigned n = c < 224 ? 1 : c < 240 ? 2 : 3;
    c &= 63 >> n;
    require(s.size() - i >= n);
    for (unsigned j = 0; j < n; j++) {
        unsigned continuation = static_cast<unsigned char>(s[i++]);
        require((continuation & 192) == 128);
        c = (c << 6) | (continuation & 63);
    }
    require(c >= (n == 1 ? 128u : n == 2 ? 2048u : 65536u) && c <= 0x10ffff && (c < 0xd800 || c > 0xdfff));
    return c;
}
void checkText(std::string_view s) {
    require(s.size() <= 2048);
    for (size_t i = 0; i < s.size();) {
        auto c = next(s, i);
        require(c >= 32 && !(c >= 127 && c <= 159) && !(c >= 0x202a && c <= 0x202e) &&
                !(c >= 0x2066 && c <= 0x2069));
    }
}
bool combining(uint32_t c) {
    return (c >= 0x300 && c <= 0x36f) || (c >= 0x64b && c <= 0x65f) || c == 0x670 || c == 0x3099 ||
           c == 0x309a || (c >= 0xfe00 && c <= 0xfe0f);
}
void filter(Key &k, Flags available) {
    if (!has(available, k))
        k.clear();
}
} // namespace

void Party::install(std::span<const Pack> input) {
    require(input.size() <= 32);
    std::map<Key, const Pack *> pending;
    std::set<Key> ready;
    std::map<Key, Actor> cast;
    std::map<Key, Line> script;
    for (auto &p : input) {
        require(p.version == 1 && token(p.id) && pending.emplace(p.id, &p).second &&
                p.dependencies.size() <= 32 && p.actors.size() <= 32 && p.lines.size() <= 256);
        std::set<Key> unique;
        for (auto &k : p.dependencies)
            require(token(k) && unique.insert(k).second);
    }
    while (!pending.empty()) {
        auto it = std::find_if(pending.begin(), pending.end(), [&](auto &entry) {
            auto &deps = entry.second->dependencies;
            return std::all_of(deps.begin(), deps.end(), [&](auto &d) { return ready.contains(d); });
        });
        require(it != pending.end());
        auto &p = *it->second;
        auto own = [&](auto &id) { return qualified(id) && id.starts_with(p.id + "."); };
        for (auto &a : p.actors) {
            auto ok = [](auto &k) { return k.empty() || qualified(k); };
            require(own(a.id) && ok(a.model) && ok(a.motion) && ok(a.portrait) && a.support.experience >= 1 &&
                    a.support.experience <= 8 && a.support.gold >= 1 && a.support.gold <= 8 &&
                    cast.emplace(a.id, a).second);
        }
        for (auto &l : p.lines) {
            auto provider = l.speaker.substr(0, l.speaker.find('.'));
            require(own(l.id) && cast.contains(l.speaker) &&
                    (provider == p.id || std::find(p.dependencies.begin(), p.dependencies.end(), provider) !=
                                             p.dependencies.end()) &&
                    token(l.map) && (l.flag.empty() || qualified(l.flag)) && l.priority <= 999 &&
                    !l.text[0].empty() && script.size() < 1024);
            for (auto &s : l.text)
                checkText(s);
            require(script.emplace(l.id, l).second);
        }
        ready.insert(p.id);
        pending.erase(it);
    }
    actors.swap(cast);
    lines.swap(script);
    cancel();
}

bool Party::active(const Key &id) const {
    return actors.contains(id) && members.contains(id);
}
bool Party::join(const Key &id) {
    return actors.contains(id) && members.size() < 64 && members.insert(id).second;
}
bool Party::leave(const Key &id) {
    if (!active(id))
        return false;
    if (current && current->speaker == id)
        cancel();
    return members.erase(id);
}
std::optional<Actor> Party::resolve(const Key &id, Flags available) const {
    if (!active(id))
        return {};
    auto a = actors.at(id);
    filter(a.model, available);
    filter(a.motion, available);
    if (a.model.empty())
        a.motion.clear();
    filter(a.portrait, available);
    return a;
}

std::optional<Support> Party::battle() const {
    for (auto &id : members)
        if (active(id)) {
            auto r = actors.at(id).support;
            if (r.experience != 1 || r.gold != 1)
                return Support{id, r};
        }
    return {};
}
Page Party::page(const Line &line, Language language) const {
    auto i = static_cast<unsigned>(language);
    if (i >= line.text.size() || line.text[i].empty())
        language = Language::en;
    return {line.id, line.speaker, actors.at(line.speaker).portrait,
            line.text[static_cast<unsigned>(language)], language};
}
bool Party::begin(Place place, Language language, Flags available) {
    if (current)
        return false;
    const Line *best = nullptr;
    for (auto &[id, l] : lines)
        if (l.map == place.map && active(l.speaker) && (l.flag.empty() || has(place.flags, l.flag)) &&
            (!best || l.priority > best->priority))
            best = &l;
    if (!best)
        return false;
    current = page(*best, language);
    filter(current->portrait, available);
    return true;
}
void Party::reveal(size_t count) {
    if (!current || !count)
        return;
    auto &i = current->visibleBytes;
    auto &s = current->text;
    while (i < s.size()) {
        auto at = i;
        if (!combining(next(s, i))) {
            if (!count) {
                i = at;
                break;
            }
            --count;
        }
    }
}
bool Party::finish() {
    if (!current || !current->complete())
        return false;
    if (log.size() == 64)
        log.erase(log.begin());
    log.push_back(current->id);
    cancel();
    return true;
}
std::vector<Page> Party::history(Language language, Flags available) const {
    std::vector<Page> pages;
    for (auto &id : log)
        if (auto it = lines.find(id); it != lines.end()) {
            auto &p = pages.emplace_back(page(it->second, language));
            p.visibleBytes = p.text.size();
            filter(p.portrait, available);
        }
    return pages;
}

std::string Binding::name() const {
    require(digest(disc) && token(profile) && slot >= 1 && slot <= 42 && digest(log));
    return disc + "." + profile + "." + std::to_string(slot) + "." + log + ".party";
}
std::string Party::save(const Binding &key) const {
    std::string out = "party 2\n" + key.name() + "\n";
    for (auto &id : members)
        out += "member " + id + "\n";
    for (auto &id : log)
        out += "read " + id + "\n";
    if (current)
        out += "page " + current->id + " " + std::to_string(static_cast<unsigned>(current->language)) + " " +
               std::to_string(current->visibleBytes) + "\n";
    return out + "end\n";
}
bool Party::restore(const Binding &key, std::string_view data) {
    if (data.size() > 16384)
        return false;
    auto take = [&](char delim = '\n') {
        auto end = data.find(delim);
        require(end != data.npos);
        auto value = data.substr(0, end);
        data.remove_prefix(end + 1);
        return value;
    };
    try {
        auto version = take();
        require((version == "party 1" || version == "party 2") && take() == key.name());
        std::set<Key> roster;
        std::vector<Key> past;
        std::optional<Page> open;
        bool sawPage = false;
        while (data != "end\n") {
            require(!sawPage);
            auto kind = take(' ');
            if (kind == "member") {
                std::string id(take());
                require(qualified(id) && roster.size() < 64 && roster.insert(id).second);
            } else if (kind == "read" && version == "party 2") {
                auto id = take();
                require(qualified(id) && past.size() < 64);
                past.emplace_back(id);
            } else if (kind == "page" && version == "party 2") {
                sawPage = true;
                std::string id(take(' '));
                auto number = [](std::string_view s) {
                    unsigned n{};
                    auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
                    require(ec == std::errc{} && p == s.data() + s.size());
                    return n;
                };
                unsigned lang = number(take(' ')), bytes = number(take());
                require(qualified(id) && lang <= unsigned(Language::ko) && bytes <= 2048);
                if (auto it = lines.find(id); it != lines.end()) {
                    require(roster.contains(it->second.speaker));
                    open = page(it->second, static_cast<Language>(lang));
                    open->portrait.clear();
                    require(bytes <= open->text.size() &&
                            (bytes == open->text.size() ||
                             (static_cast<unsigned char>(open->text[bytes]) & 192) != 128));
                    open->visibleBytes = bytes;
                }
            } else
                return false;
        }
        members.swap(roster);
        log.swap(past);
        current.swap(open);
        return true;
    } catch (const std::invalid_argument &) {
        return false;
    }
}
} // namespace bianca::party
