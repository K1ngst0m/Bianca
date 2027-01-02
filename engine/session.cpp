#include "guest_actor.hpp"
#include "item_table.hpp"
#include "adapter.hpp"
#include "encounter_reader.hpp"
#include "story.hpp"
#include "travel_reader.hpp"
#include "wild_reader.hpp"
#include "script_reader.hpp"
#include "screen.hpp"
#include "rules.hpp"
#include "growth_reader.hpp"
#include "bestiary.hpp"
#include "stage_reader.hpp"
#include "supplies_reader.hpp"
#include "services.hpp"
#include "field_reader.hpp"
#include "line_reader.hpp"
#include "geometry.hpp"
#include "native.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace bianca {
namespace detail {
unsigned party(Memory, std::array<Member, 8> &);
Stream music(Memory);
std::optional<Clock> clock(Memory);
std::optional<Camera> lens(Memory);
std::optional<uint32_t> fieldFlash(Memory);
void scanout(Memory, uint64_t, unsigned, unsigned &, Fade &, Fade &);
std::optional<Rig> rig(Memory);
} // namespace detail
namespace {
using detail::Bytes;
using detail::Memory;
struct Edition {
    std::string_view code, disc, elf;
};
constexpr Edition supported[] = {
#define EDITION(lang, title, disc, elf, sector, size) {lang, disc, elf},
#include "../tools/editions.inc"
#undef EDITION
};

struct Previous {
    Scene scene{};
    Owner owner{};
    int focus = -1, cursor = -1, message{};
    std::array<char, 16> map{};
    std::array<char, 512> text{};
    size_t length{};
    Stream stream{};
    std::array<uint16_t, 8> members{};
    unsigned count{};
};
} // namespace

const Panel *View::focus() const {
    const Panel *found = nullptr;
    bool ambiguous = false;
    for (const auto &p : panels) {
        if (!p.selectable())
            continue;
        if (!found || p.depth > found->depth) {
            found = &p;
            ambiguous = false;
        } else if (found->depth == p.depth) {
            ambiguous = true;
        }
    }
    return ambiguous ? nullptr : found;
}

const Panel *View::battleCommand() const {
    if (owner != Owner::battle || scene != Scene::battle || !(available & windows))
        return nullptr;
    const auto *p = focus();
    // Only the two verified Japanese command layers. The enemy list can
    // survive both layers and remain visible during action playback.
    if (!p || (p->window != 13 && p->window != 14) || p->rows[p->cursor].text.empty())
        return nullptr;
    return p;
}

struct Session::Impl {
    Bytes memory;
    std::string_view lang, disc;
    unsigned caps{};
    View v;
    Previous last;
    std::array<uint16_t, 16> commands{};
    std::array<Panel, 32> panels{};
    std::array<Row, 32 * (0x750 / 40)> rows{};
    std::array<Actor, 256> actors{};
    std::array<Enemy, 8> enemies{};
    std::array<Item, 260> bag{};
    std::array<Event, 7> events{};
    unsigned front = 512;
    Fade queued, visible;
    std::array<Member, 8> members{};
    uint64_t serial{}, generation{}, sequence{};
    bool fresh = true;

    explicit Impl(Open request) {
        for (const auto &ed : supported)
            if (request.disc == ed.disc && request.executable == ed.elf) {
                lang = ed.code;
                disc = ed.disc;
            }
        if (lang.empty())
            throw std::invalid_argument("Unrecognized disc and program pair");
        caps = Capability::scene | Capability::dialogue | storyData | fieldData | encounterData | lineData | scriptData | rulesData | stageData | suppliesData | bestiaryData | travelData;
        if (lang == "ja")
            caps |= windows | cast | inventory | Capability::enemies | geometry | roster | audio |
                    presentation | timeOfDay | globalEvents;
        if ((lang == "en" || lang == "es" || lang == "it"))
            caps |= timeOfDay;
        if (request.major != api_major || request.minor > api_minor || (request.required & ~caps))
            throw std::invalid_argument("Unsupported session version or capabilities");
    }
    void readPanels(Memory m) {
        const unsigned depth = m.half(0x7451f8);
        if (depth > commands.size())
            return;
        for (unsigned i = 0; i < depth; ++i)
            commands[i] = m.half(0x7451fa + 2 * i);
        v.stack = {commands.data(), depth};
        v.available |= windows;
        const bool battle = v.scene == Scene::battle;
        const bool service =
            !depth && v.scene == Scene::field && v.message.state >= 1 && v.message.state <= 3;
        if (!battle && !service && (!depth || commands[0] != 1))
            return;
        unsigned count = 0, used = 0;
        bool choice = false;
        for (unsigned i = 0; i < (battle ? 32u : 16u); ++i) {
            const unsigned w = 0x72e6b0 + i * 0xb44;
            const auto level = m.half(w + 0x86a);
            if (!level || (!battle && level > std::max(1u, depth)) || m.bytes[w + 0x87f])
                continue;
            const auto n = m.half(w + 0x870), cols = m.half(w + 0x872), y = m.half(w + 0x86e);
            const unsigned stride = m.bytes[w + 0x87d] ? 40 : 64;
            if ((service && !n) || !cols || cols > 12 || n > 0x750 / stride ||
                (battle && (y >= 448 || !n || (i < 12 && i % 3))))
                continue;
            bool visible = false;
            for (unsigned j = 0; j < n; ++j) {
                auto text = m.string(w + 0x108 + j * stride, stride);
                rows[used + j] = {text, m.word(w + 4 * j)};
                visible |= !text.empty();
            }
            if (battle && !visible)
                continue;
            auto cursor = m.read<int16_t>(w + 0x874);
            choice |= cursor >= 0 && cursor < n;
            panels[count++] = {uint16_t(i),
                               level,
                               m.half(w + 0x86c),
                               y,
                               m.half(w + 0x862),
                               m.half(w + 0x864),
                               cols,
                               cursor,
                               m.bytes[w + 0x878] != 0 || (service && m.bytes[w + 0x87e] == 2),
                               m.string(w + 0x8b4, 64),
                               {rows.data() + used, n}};
            used += n;
        }
        if (service && !choice)
            return;
        v.panels = {panels.data(), count};
        if (service && v.focus())
            v.owner = Owner::service;
        else if (depth && !battle)
            v.owner = Owner::command;
    }
    void readActors(Memory m, bool changed) {
        const unsigned n = m.word(0x7fb7b8);
        if (n > actors.size() || changed)
            for (auto &a : actors)
                a.instance = 0;
        if (n > actors.size())
            return;
        for (unsigned i = 0; i < n; ++i) {
            const unsigned p = 0x7b7b00 + i * 0x3e0;
            auto &a = actors[i];
            auto model = m.word(p + 0x120), slot = m.word(p + 0x128);
            auto pose = m.pose(p);
            if (!a.instance || model != a.model || slot != a.slot || pose.valid != a.pose.valid)
                a.instance = ++serial;
            a = {pose, i, model, m.word(p + 0x144), slot, a.instance};
        }
        for (unsigned i = n; i < previousCount; ++i)
            actors[i].instance = 0;
        previousCount = n;
        v.actors = {actors.data(), n};
        v.available |= cast;
    }
    unsigned previousCount{};
    void readInventory(Memory m) {
        v.items = m.read<decltype(v.items)>(0x788138);
        unsigned n = 0;
        for (unsigned i = 0; i < bag.size(); ++i) {
            auto item = m.half(0x79ae06 + 2 * i), qty = m.half(0x79ae06 + 520 + 2 * i);
            if (item || qty)
                bag[n++] = {item, qty};
        }
        v.bag = {bag.data(), n};
        v.available |= inventory;
    }
    void readEnemies(Memory m) {
        unsigned n = 0;
        for (unsigned i = 0; i < 8; ++i) {
            const unsigned p = 0x7464e4 + 0x12c * i + 12, ptr = m.word(p);
            if (!ptr)
                continue;
            const unsigned delta = ptr - 0x748580, hp = m.word(p + 12);
            if (delta % 0x1e0 || delta / 0x1e0 >= 8 || hp > 99999)
                return;
            enemies[n++] = {i, delta / 0x1e0, hp, m.string(ptr + 0x80, 32)};
        }
        v.enemies = {enemies.data(), n};
        v.available |= Capability::enemies;
    }
    void publish(bool changed) {
        unsigned n = 0;
        auto emit = [&](Change kind) {
            v.stamp.sequence = ++sequence;
            events[n++] = {v.stamp, kind};
        };
        auto *panel = v.focus();
        const int id = panel ? int(panel->window) : -1;
        const int cursor = panel ? panel->cursor : -1;
        if (!fresh) {
            if (changed)
                emit(Change::scene);
            if (last.message != v.message.state ||
                std::string_view(last.text.data(), last.length) != v.message.text)
                emit(Change::message);
            if (id != last.focus)
                emit(Change::focus);
            if (cursor != last.cursor)
                emit(Change::selection);
            if (v.owner != last.owner)
                emit(Change::owner);
        }
        if (!fresh && (v.available & audio) && v.music != last.stream)
            emit(Change::stream);
        bool altered = last.count != v.party.size();
        for (size_t i = 0; i < v.party.size(); ++i) {
            altered |= last.members[i] != v.party[i].record;
            last.members[i] = v.party[i].record;
        }
        if (!fresh && altered)
            emit(Change::party);
        last.count = v.party.size();
        last.stream = v.music;
        v.events = {events.data(), n};
        last.owner = v.owner;
        last.scene = v.scene;
        last.focus = id;
        last.cursor = cursor;
        last.message = v.message.state;
        last.map.fill(0);
        v.map.copy(last.map.data(), last.map.size());
        last.length = v.message.text.copy(last.text.data(), last.text.size());
        fresh = false;
    }
};

Session::Session(Open request) : impl(new Impl(request)) {}
Session::~Session() {
    delete impl;
}
std::string_view Session::language() const {
    return impl->lang;
}
std::string_view Session::disc() const {
    return impl->disc;
}
unsigned Session::capabilities() const {
    return impl->caps;
}
const View &Session::view() const {
    return impl->v;
}
bool readCollision(const View &, detail::Memory, Collision &);
bool Session::collision(Stamp stamp, Collision &out) const {
    out.clear();
    if (!(impl->caps & geometry) || impl->fresh || stamp != impl->v.stamp || impl->v.scene != Scene::field ||
        impl->v.map.empty())
        return false;
    if (!readCollision(impl->v, {impl->memory}, out)) {
        out.clear();
        return false;
    }
    out.stamp = stamp;
    return true;
}
std::optional<Rig> Session::ship(Stamp stamp) const {
    if (!(impl->caps & presentation) || impl->fresh || stamp != impl->v.stamp ||
        impl->v.scene != Scene::field || impl->v.map != "saout")
        return {};
    return detail::rig({impl->memory});
}
bool Session::screen(Stamp stamp, Screen &out) const {
    out = {};
    if (!(impl->caps & scriptData) || impl->fresh || stamp != impl->v.stamp)
        return false;
    Memory m{impl->memory};
    constexpr unsigned p = 0x7a2d40, t = 0x935f50;
    if (m.word(p - 16) != p)
        return false;
    Transition fade{Transition::Phase(m.word(p)), m.read<float>(p + 4), m.read<float>(p + 8)};
    Tint tint{m.read<int>(t), m.read<int>(t + 4), m.read<int>(t + 8),
              m.read<std::array<unsigned, 3>>(t + 12)};
    if (fade.valid())
        out.transition = fade;
    if (tint.valid())
        out.tint = tint;
    if (!out.transition && !out.tint)
        return false;
    out.stamp = stamp;
    return true;
}
bool Session::flags(Stamp stamp, EventFlags &out) const {
    if (!(impl->v.available & globalEvents) || impl->fresh || stamp != impl->v.stamp) {
        out = {};
        return false;
    }
    out.stamp = stamp;
    out.bits = detail::Memory{impl->memory}.read<decltype(out.bits)>(0x84ca80);
    return true;
}
bool Session::line(Stamp stamp, Line &out) const {
    out = {};
    if (impl->fresh || !(impl->caps & lineData) || stamp != impl->v.stamp)
        return false;
    if (!detail::LineReader({impl->memory}).read(out, impl->v, impl->lang))
        return false;
    out.session = this;
    return true;
}
bool Session::field(Stamp stamp, Field &out) const {
    out = {};
    if (impl->fresh || !(impl->caps & fieldData) || stamp != impl->v.stamp ||
        (impl->v.scene != Scene::field && impl->v.scene != Scene::world) || impl->v.map.empty())
        return false;
    return detail::readField({impl->memory}, impl->v, out);
}
bool Session::merchants(Stamp stamp, Merchants &out) const {
    if (!impl->fresh && impl->v.scene != Scene::unknown && (impl->caps & suppliesData) &&
        impl->v.stamp == stamp && impl->memory.size() >= Merchants::address + Merchants::length &&
        out.load(impl->memory.subspan(Merchants::address, Merchants::length))) {
        using Table = detail::ItemTable;
        auto &store = out.stores[Table::sundries];
        if (impl->memory.size() >= 0x2000000 && Table::local({impl->memory}) &&
            store.town == 10 && store.chapters == 6 && store.kind == 2 && store.shelf.count == 6)
            store.shelf.offers[store.shelf.count++] = {Table::count + 3, 0};
        return true;
    }
    out = {};
    return false;
}
bool Session::supplies(Stamp stamp, Supplies &out) const {
    out.stamp = {};
    out.party.clear();
    out.bag.clear();
    if (!impl->fresh && impl->v.scene != Scene::unknown && (impl->caps & suppliesData) &&
        impl->v.stamp == stamp) {
        const Memory m{impl->memory};
        std::array<Member, 8> members;
        unsigned n = detail::party(m, members);
        if (n && n == m.word(0x799df0) &&
            detail::readSupplies(m, std::span(members).first(n), out)) {
            out.stamp = stamp;
            return true;
        }
    }
    out = {};
    return false;
}
bool Session::stage(Stamp stamp, Stage &out) const {
    if (!impl->fresh && (impl->caps & stageData) && stamp == impl->v.stamp &&
        detail::readStage({impl->memory}, impl->v, out))
        return true;
    out = {};
    return false;
}
bool Session::displayStage(Stamp stamp, Stage &out) const {
    if (!impl->fresh && (impl->caps & stageData) && stamp == impl->v.stamp &&
        detail::readStage({impl->memory}, impl->v, out, true))
        return true;
    out = {};
    return false;
}
std::optional<uint32_t> Session::fieldFlash(Stamp stamp) const {
    if (impl->fresh || !(impl->caps & presentation) || stamp != impl->v.stamp ||
        impl->v.scene != Scene::field || impl->v.map != "caout1")
        return {};
    return detail::fieldFlash({impl->memory});
}
bool Session::recruitment(Stamp stamp, Recruitment &out) const {
    out = {};
    Story events;
    if (!(impl->caps & bestiaryData) || !story(stamp, events))
        return false;
    const Memory m{impl->memory};
    const auto level = m.word(0x788178), cap = m.word(0x788174);
    if (!level || !cap || cap > 99 || level > 99)
        return false;
    Recruitment value{};
    value.stamp = stamp;
    value.level = std::min(level, cap);
    value.wagon = m.bytes[0x799dfc] != 0;
    value.metKeeper = *events.test(Milestone::metMonsterKeeper);
    value.boughtWagon = *events.test(Milestone::wagonPurchased);
    for (unsigned i = 10; i < 210; ++i) {
        auto p = 0x788030 + 348 * i;
        if (!m.bytes[p])
            continue;
        auto id = m.half(p + 54);
        if (id >= value.owned.size())
            return false;
        ++value.owned[id == 10 ? 2 : id];
        ++value.stored;
    }
    out = value;
    return true;
}
bool Session::bestiary(Stamp stamp, Bestiary &out) const {
    out = {};
    if (impl->fresh || !(impl->caps & bestiaryData) || stamp != impl->v.stamp)
        return false;
    const Memory m{impl->memory};
    const auto cp = m.word(0x7047b4), en = m.word(0x70478c);
    if (cp < 0x480000 || cp > m.bytes.size() - Bestiary::peopleBytes || (cp & 3) ||
        en < 0x480000 || en > m.bytes.size() - Bestiary::areaBytes || (en & 3) ||
        m.word(0x7047c4) != cp + Bestiary::monsterStart || m.word(0x704790) != en + 32 ||
        m.word(0x704798) != en + Bestiary::areaBytes)
        return false;
    if (!out.load(m.bytes.subspan(cp, Bestiary::peopleBytes), m.bytes.subspan(en, Bestiary::areaBytes),
                  m.bytes.subspan(0x6db270, 48)))
        return false;
    out.events.load(detail::EncounterReader(m).catalog());
    return true;
}
bool Session::growth(Stamp stamp, unsigned character, Growth &out) const {
    out = {};
    if (impl->fresh || !(impl->caps & rulesData) || stamp != impl->v.stamp || character >= Rules::peopleCount)
        return false;
    const Memory m{impl->memory};
    auto cp = m.word(0x7047b4);
    if (cp < 0x480000 || cp > m.bytes.size() - Rules::peopleBytes || m.word(cp) != 0x41525043 ||
        m.word(0x7047b8) != cp + 32 || m.half(cp + 32 + 160 * character) != character ||
        !detail::readGrowth(m, character, out))
        return false;
    out.stamp = stamp;
    return true;
}
bool Session::rules(Stamp stamp, Rules &out) const {
    out = {};
    if (impl->fresh || !(impl->caps & rulesData) || stamp != impl->v.stamp)
        return false;
    const Memory m{impl->memory};
    const auto cp = m.word(0x7047b4), im = m.word(0x7047d0);
    using Table = detail::ItemTable;
    const bool extended = Table::active(m);
    if (cp < 0x480000 || cp > m.bytes.size() - Rules::peopleBytes || (cp & 3) ||
        im < 0x480000 || im > m.bytes.size() - Rules::actionBytes || (im & 3) ||
        m.word(0x7047b8) != cp + 32 || m.word(0x7047bc) != cp + Rules::peopleBytes ||
        (!extended && m.word(0x7047d4) != im + 32) || m.word(0x7047d8) != im + Rules::skillStart)
        return false;
    auto liveItems = extended ? m.bytes.subspan(Table::data, Table::extended * Table::stride) : detail::Bytes{};
    return out.load(m.bytes.subspan(cp, Rules::peopleBytes), m.bytes.subspan(im, Rules::actionBytes), liveItems);
}
bool Session::topics(Stamp stamp, TopicHistory &out) const {
    out = {};
    if (!impl->fresh && (impl->caps & scriptData) && stamp == impl->v.stamp &&
        detail::ScriptReader{{impl->memory}}.topics(impl->v, out))
        return true;
    out = {};
    return false;
}
bool Session::scripts(Stamp stamp, Scripts &out) const {
    if (!impl->fresh && (impl->caps & scriptData) && stamp == impl->v.stamp &&
        detail::ScriptReader{{impl->memory}}.read(impl->v,out))
        return true;
    out = {};
    return false;
}
bool Session::wild(Stamp stamp, WildAtlas &out) const {
    Story events;
    if ((impl->caps & bestiaryData) && story(stamp, events)) {
        if (auto value = detail::wildAtlas({impl->memory}, *events.era())) {
            out = std::move(*value);
            out.stamp = stamp;
            return true;
        }
    }
    out = {};
    return false;
}
bool Session::travel(Stamp stamp, Travel &out) const {
    Story events;
    if ((impl->caps & travelData) && story(stamp, events) && detail::readTravel({impl->memory}, events, out))
        return true;
    out = {};
    return false;
}
bool Session::story(Stamp stamp, Story &out) const {
    out = {};
    if (impl->fresh || impl->v.scene == Scene::unknown || !(impl->caps & storyData) || stamp != impl->v.stamp)
        return false;
    const Memory m{impl->memory};
    constexpr std::array<uint16_t, 8> widths{10240, 128, 128, 256, 256, 256, 512, 64};
    if (m.read<std::array<uint16_t, 8>>(0x6e3e00) != widths || m.word(0x84d83c) >= 128)
        return false;
    decltype(out.regions) keys{};
    for (unsigned i = 0; i < keys.size(); ++i) {
        auto p = m.word(0x6e4d70 + 4 * i);
        if (p < 0x6e4000 || p > 0x6e4d6d || m.string(p, 3, true).size() != 2)
            return false;
        keys[i] = m.read<std::array<char, 2>>(p);
    }
    out.stamp = stamp;
    out.active = m.word(0x84d83c);
    out.regions = keys;
    out.banks = m.read<decltype(out.banks)>(0x84ca80);
    out.elderDaughter = detail::GuestActor::saved(m);
    return true;
}
bool Session::encounter(Stamp stamp, Encounter &out) const {
    out = {};
    if (impl->fresh || !(impl->caps & encounterData) || stamp != impl->v.stamp ||
        impl->v.scene != Scene::battle)
        return false;
    if (!detail::EncounterReader({impl->memory}).read(out)) {
        out = {};
        return false;
    }
    out.stamp = stamp;
    return true;
}
void Session::reset() {
    impl->front = 512;
    impl->queued = impl->visible = {};
    impl->memory = {};
    impl->fresh = true;
    impl->v = {};
}
const View &Adapter::observe(Session &s, uint64_t frame, uint16_t pad, Bytes bytes, unsigned frontPage) {
    auto &a = *s.impl;
    auto &v = a.v;
    if (bytes.size() != 0x2000000 || !frame)
        throw std::invalid_argument("Invalid runtime sample");
    if (!a.fresh && frame != v.stamp.tick + 1)
        throw std::logic_error("Non-contiguous tick, reset on restore");
    a.memory = bytes;
    const Memory m{bytes};
    v = {};
    const detail::Game game{m};
    v.scene = game.scene();
    v.map = game.map();
    v.loading = game.loading();
    v.field_mask = game.fieldMask();
    const bool changed = a.fresh || a.last.scene != v.scene || v.map != std::string_view(a.last.map.data());
    if (changed)
        ++a.generation;
    v.stamp = {a.generation, frame, a.sequence};
    v.pad = pad;
    v.available = Capability::scene | dialogue;
    // The Japanese event accessor bounds bank zero using the first halfword
    // in this table. Other banks require the stricter story() checks.
    if ((a.caps & globalEvents) && v.scene != Scene::unknown && m.half(0x6e3e00) == 10240 &&
        m.half(0x6e3e02) == 128)
        v.available |= globalEvents;
    if (m.word(0x7fb7b8) > 0 && m.word(0x7fb7b8) <= 256)
        v.player = m.pose(0x7b7b00);
    auto &msg = v.message;
    msg.state = game.reveal().state;
    if (msg.state >= 1 && msg.state <= 3) {
        msg.text = game.message();
        if (!msg.text.empty()) {
            msg.length = game.reveal().length;
            auto pen = game.reveal().pen;
            if (std::isfinite(pen))
                msg.printed = pen;
        }
        v.owner = Owner::dialogue;
    } else if ((v.scene == Scene::field || v.scene == Scene::world) && (v.field_mask & 3) == 3)
        v.owner = Owner::movement;
    if (v.scene == Scene::battle)
        v.owner = Owner::battle;
    if (a.caps & windows)
        a.readPanels(m);
    if (a.caps & cast)
        a.readActors(m, changed);
    if (a.caps & inventory)
        a.readInventory(m);
    if ((a.caps & enemies) && v.scene == Scene::battle)
        a.readEnemies(m);
    if (a.caps & roster) {
        const auto n = detail::party(m, a.members);
        if (n) {
            v.party = {a.members.data(), n};
            v.available |= roster;
            if (auto money = m.word(0x79ade0); money <= 9999999)
                v.gold = money;
        }
    }
    if (a.caps & audio) {
        v.music = detail::music(m);
        v.available |= audio;
    }
    if ((a.caps & timeOfDay) && (v.clock = detail::clock(m)))
        v.available |= timeOfDay;
    if (a.caps & presentation) {
        detail::scanout(m, frame, frontPage, a.front, a.queued, a.visible);
        v.display = {detail::lens(m), a.queued, a.visible};
        if (v.display.camera || a.queued.amount || a.visible.amount)
            v.available |= presentation;
    }
    a.publish(changed);
    return v;
}
} // namespace bianca
