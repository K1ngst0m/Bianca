// Synthetic observations only. No game data, graphics or sound dependencies.
#include "../engine/adapter.hpp"
#include "../engine/geometry.hpp"
#include "../engine/headless.hpp"
#include "../engine/outcome.hpp"
#include "../engine/runtime.hpp"
#include "../engine/scratch.hpp"
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <vector>
using namespace bianca;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) {                                                                                       \
            std::fprintf(stderr, "failure at line %d: %s\n", __LINE__, #expr);                               \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (false)
static constexpr Open editions[] = {
#define EDITION(lang, title, disc, elf, sector, size) {disc, elf},
#include "editions.inc"
#undef EDITION
};

template <class F> void rejects(F fn) {
    try {
        fn();
    } catch (const std::logic_error &) {
        return;
    }
    CHECK(false);
}

template <unsigned Bytes, unsigned Width, unsigned Height> void uploadTest() {
    std::vector<uint8_t> expected(4194304), actual(expected);
    uint32_t offsets[Height][Width];
    for (unsigned y = 0; y < Height; y++)
        for (unsigned x = 0; x < Width; x++)
            offsets[y][x] = (Width * y + x) * Bytes;
    // Last VRAM page, transfer split across chunks, page edges and coordinate wrap.
    constexpr unsigned base = 16352, stride = 8, dx = 2045, dy = 2046, width = 161, height = 70;
    unsigned x = 0, y = 0;
    bool active = true;
    for (unsigned sent = 0; sent < width * height; sent += 16) {
        uint8_t payload[Bytes * 16];
        for (unsigned i = 0; i < 16; i++) {
            unsigned j = sent + i;
            auto sx = (dx + j % width) % 2048, sy = (dy + j / width) % 2048;
            unsigned page = sx / Width + sy / Height * (stride * 64 / Width);
            for (unsigned b = 0; b < Bytes; b++) {
                auto v = uint8_t(j + 53 * b);
                payload[Bytes * i + b] = v;
                if (j < width * height)
                    expected[(base * 256 + page * 8192 + offsets[sy % Height][sx % Width] + b) %
                             expected.size()] = v;
            }
        }
        detail::upload<Bytes>(actual.data(), offsets, base, stride, dx, dy, width, height, x, y, active,
                              payload, sizeof payload);
    }
    CHECK(!active && x == 0 && y == height && actual == expected);
}

static void soundTest() {
    struct Voice {
        unsigned ssa{}, block[2]{}, position{}, phase{}, pitch{};
        bool key_on{};
    };
    struct {
        Voice voices[24];
    } cores[2]{};
    detail::SoundCapture recorder;
    auto &left = cores[0].voices[0];
    left = {0x2808, {0x2810, 0}, 4096, 3, 4096, false};
    recorder.note(10, 0, CueKind::keyOn);
    auto first = recorder.sample(100, cores);
    CHECK(first.discontinuity && first.cues.empty() && !first.channels[0].ringFrame);
    cores[0].voices[1].ssa = 0xa808;
    recorder.note(102, 23, CueKind::keyOn);
    recorder.note(102, 23, CueKind::keyOff);
    auto live = recorder.sample(110, cores);
    CHECK(!live.discontinuity && live.cues.size() == 2 && live.channels[0].ringFrame == 29);
    CHECK(live.cues.front().kind == CueKind::keyOn && live.cues.back().kind == CueKind::keyOff);
    left.key_on = true;
    live = recorder.sample(120, cores);
    CHECK(!live.discontinuity && live.cues.empty() && !live.channels[0].ringFrame);
    for (int i = 0; i < 1025; i++)
        recorder.note(122, 0, CueKind::loop);
    live = recorder.sample(123, cores);
    CHECK(live.discontinuity && live.cues.empty());
    recorder.note(124, 47, CueKind::end);
    recorder.reset();
    CHECK(recorder.sample(1, cores).cues.empty());
}

int main() {
    soundTest();
    uploadTest<1, 128, 64>();
    uploadTest<4, 64, 32>();
    for (unsigned length : {0u, 1u, 8u, 9u, 127u}) {
        std::vector<unsigned> source(length, 3);
        detail::Handlers<unsigned> outer(source);
        source.assign(length + 1, 8);
        detail::Handlers<unsigned> inner(source);
        source.clear();
        CHECK(outer.values.size() == length && inner.values.size() == length + 1);
        CHECK(std::all_of(outer.values.begin(), outer.values.end(), [](unsigned n) { return n == 3; }));
        CHECK(inner.values.back() == 8);
    }
    constexpr Outcome victory{Result::victory, 1352, 560};
    static_assert(Rewards{}.apply(victory) == victory);
    static_assert(Rewards{8, 6}.apply(victory) == Outcome{Result::victory, 10816, 3360});
    static_assert(Rewards{1, 8}.apply(victory) == Outcome{Result::victory, 1352, 4480});
    static_assert(Rewards{8, 1}.apply(victory) == Outcome{Result::victory, 10816, 560});
    static_assert(Rewards{0, 9}.apply(victory) == victory);
    static_assert(Rewards{8, 8}.apply({Result::victory, 0, UINT32_MAX}).gold == UINT32_MAX);
    static_assert(Rewards{8, 8}.apply({Result::victory, 99999998, 9999998}) ==
                  Outcome{Result::victory, 99999999, 9999999});
    for (auto outcome : {Result::unresolved, Result::escape, Result::defeat}) {
        const Outcome original{outcome, 500, 300};
        CHECK((Rewards{8, 8}.apply(original) == original));
    }
    {
        detail::BattleLog fight;
        View frame{};
        frame.stamp = {1, 100};
        frame.scene = Scene::battle;
        Enemy target{0, 3, 27, {}};
        Member hero{};
        hero.record = 7;
        hero.hp = 51;
        frame.party = {&hero, 1};
        frame.enemies = {&target, 1};
        CHECK(fight.sample(frame).changes.empty());
        ++frame.stamp.tick;
        hero.hp += 4;
        target.hp = 0;
        Tally reward{victory, Rewards{2, 3}.apply(victory)};
        fight.award(reward);
        auto result = fight.sample(frame);
        CHECK(result.victory == reward && result.changes.size() == 2 && !result.overflow);
        CHECK(result.changes[0].record == 7 && result.changes[0].hp == 55);
        CHECK(result.changes[1].side == VitalChange::Side::enemy && !result.changes[1].hp);
        ++frame.stamp.tick;
        target.hp = 70;
        ++target.group;
        result = fight.sample(frame);
        CHECK(!result.victory && result.changes.empty());
        ++frame.stamp.generation;
        ++frame.stamp.tick;
        hero.hp = 1;
        CHECK(fight.sample(frame).changes.empty());
        frame.stamp.tick += 2;
        target.hp = 3;
        CHECK(fight.sample(frame).changes.empty());
        fight.award(reward);
        fight.reset();
        CHECK(!fight.sample(frame).victory);
        fight.award(reward);
        fight.award(reward);
        CHECK(fight.sample(frame).overflow && !fight.sample(frame).overflow);
    }
    auto jp = editions[0];
    auto bad = jp;
    bad.executable = editions[1].executable;
    rejects([&] { Session s(bad); });
    bad = jp;
    ++bad.major;
    rejects([&] { Session s(bad); });
    bad = editions[1];
    bad.required = windows;
    rejects([&] { Session s(bad); });

    Session s(jp);
    std::vector<unsigned char> mem(32 * 1024 * 1024);
    auto half = [&](unsigned p, uint16_t v) { std::memcpy(mem.data() + p, &v, 2); };
    auto word = [&](unsigned p, uint32_t v) { std::memcpy(mem.data() + p, &v, 4); };
    auto string = [&](unsigned p, const char *str) {
        std::memcpy(mem.data() + p, str, std::strlen(str) + 1);
    };
    word(0x82d5f0, 0x72b880);
    word(0x7fb7b8, 1);
    word(0x7b7b00 + 12, 0x3f800000);
    half(0x7454b2, 2);
    string(0x7b7840, "a");
    string(0x745a7c, "A question");
    auto panel = [&](unsigned i, int cursor) {
        unsigned p = 0x72e6b0 + i * 0xb44;
        half(p + 0x86a, 1);
        half(p + 0x870, 2);
        half(p + 0x872, 1);
        half(p + 0x874, cursor);
        string(p + 0x108, "Accept");
        string(p + 0x148, "Decline");
        return p;
    };
    const auto parent = panel(2, 0);
    {
        Session flags(jp);
        EventFlags out;
        auto first = Adapter::observe(flags, 30, 0, mem).stamp;
        CHECK(!flags.flags(first, out) && !out.test(0));
        half(0x6e3e00, 10240);
        half(0x6e3e02, 128);
        mem[0x84ca80] = 1;
        mem[0x84ca80 + 1279] = 128;
        auto current = Adapter::observe(flags, 31, 0, mem).stamp;
        CHECK(flags.flags(current, out));
        CHECK(out.test(0) == true && out.test(1) == false && out.test(10239) == true);
        CHECK(!out.test(10240) && !out.test(UINT32_MAX));
        mem[0x84ca80] = 0;
        CHECK(out.test(0) == true);
        CHECK(!flags.flags(first, out) && !out.test(0));
        flags.reset();
        CHECK(!flags.flags(current, out));
        Session other(editions[1]);
        CHECK(!other.flags(Adapter::observe(other, 1, 0, mem).stamp, out));
    }
    const auto &v = Adapter::observe(s, 10, 0, mem);
    CHECK(v.stack.empty() && v.events.empty() && v.owner == Owner::service);
    CHECK(v.focus() && v.focus()->window == 2 && v.focus()->cursor == 0);
    Reply reply(v, true);
    Request choose{v.stamp, Intent::accept, {}, 2, 0};
    auto wrong = choose;
    wrong.row = 1;
    CHECK(reply.submit(wrong) == Status::stale);
    CHECK(reply.submit({v.stamp, Intent::advance}) == Status::wrongOwner);
    CHECK(reply.submit(choose) == Status::accepted && reply.next().buttons == 0x2000);
    CHECK(reply.submit(choose) == Status::busy);
    CHECK(Reply(v, false).submit(choose) == Status::readOnly);
    {
        View battle = v;
        battle.scene = Scene::battle;
        battle.owner = Owner::battle;
        Panel layers[]{*v.focus(), *v.focus()};
        layers[0].window = 13;
        layers[1].window = 14;
        battle.panels = layers;
        Request fight{battle.stamp, Intent::accept, {}, 13, 0};
        CHECK(!battle.battleCommand() && Reply(battle, true).submit(fight) == Status::wrongOwner);
        layers[1].dim = true;
        CHECK(battle.battleCommand() == layers);
        CHECK(Reply(battle, true).submit(fight) == Status::accepted);
        layers[0].dim = true;
        layers[1].dim = false;
        CHECK(Reply(battle, true).submit(fight) == Status::stale);
        fight.window = 14;
        CHECK(Reply(battle, true).submit(fight) == Status::accepted);
        battle.pad = 0x2000;
        CHECK(Reply(battle, true).submit(fight) == Status::held);
        battle.pad = 0;
        layers[1].window = fight.window = 12;
        CHECK(!battle.battleCommand() && Reply(battle, true).submit(fight) == Status::wrongOwner);
    }
    Cursor receiver;
    CHECK(receiver.consume(v) == Delivery::snapshot);
    CHECK(receiver.consume(v) == Delivery::duplicate);
    const auto initial = v.stamp;
    const auto instance = v.actors[0].instance;
    mem[parent + 0x87e] = 2;
    const auto child = panel(3, 1);
    Adapter::observe(s, 11, 1, mem);
    CHECK(v.panels.size() == 2 && v.panels[0].dim && v.focus()->window == 3);
    CHECK(v.focus()->rows[v.focus()->cursor].text == "Decline");
    CHECK(v.events.size() == 2 && v.events[0].change == Change::focus &&
          v.events[1].change == Change::selection);
    CHECK(v.stamp.sequence == initial.sequence + 2 && s.view().stamp == v.stamp && v.pad == 1);
    CHECK(receiver.consume(v) == Delivery::events);
    CHECK(receiver.consume(v) == Delivery::duplicate);
    rejects([&] { Adapter::observe(s, 11, 0, mem); });
    rejects([&] { Adapter::observe(s, 12, 0, {}); });
    CHECK(s.view().stamp.tick == 11);
    CHECK(Reply(v, true).submit(choose) == Status::stale);
    s.reset();
    Adapter::observe(s, 11, 1, mem);
    CHECK(v.stamp.generation != initial.generation && v.actors[0].instance != instance);
    CHECK(v.events.empty() && v.focus()->cursor == 1);
    CHECK(receiver.consume(v) == Delivery::snapshot);
    View stale;
    stale.stamp = initial;
    CHECK(receiver.consume(stale) == Delivery::stale);
    mem[child + 0x878] = 1;
    Adapter::observe(s, 12, 0, mem);
    CHECK(!v.focus() && v.owner == Owner::dialogue);
    mem[parent + 0x87e] = 0;
    half(parent + 0x870, 0xffff);
    word(0x7fb7b8, 257);
    std::memset(mem.data() + 0x745a7c, '?', 512);
    Adapter::observe(s, 13, 0, mem);
    CHECK(!v.focus() && !(v.available & cast) && v.message.text.empty());
    word(0x82d5f0, 0x747780);
    word(0x7464e4 + 12, 0x748580);
    word(0x7464e4 + 24, 41);
    Adapter::observe(s, 14, 0, mem);
    CHECK(v.enemies.size() == 1 && v.enemies[0].hp == 41);
    word(0x7464e4 + 12, 0xffffffff);
    Adapter::observe(s, 15, 0, mem);
    CHECK(!(v.available & enemies) && v.enemies.empty());
    CHECK(receiver.consume(v) == Delivery::snapshot);

    Collision out;
    CHECK(!s.collision(v.stamp, out));
    word(0x82d5f0, 0x72b880);
    constexpr unsigned root = 0x100000, group = 0x110000, points = 0x120000, face = points + 48;
    word(0x8a7f50, root);
    word(root, 1);
    string(root + 4, "[w_a ");
    word(root + 32, group);
    string(group, "*AT*");
    string(group + 8, "floor");
    word(group + 24, 1);
    word(group + 28, 2);
    word(group + 80, points);
    word(group + 84, face);
    half(face + 2, 1);
    half(face + 4, 2);
    half(face + 6, 0xffff);
    half(face + 12, 42);
    Adapter::observe(s, 16, 0, mem);
    auto sample = v.stamp;
    CHECK(s.collision(sample, out));
    CHECK(out.groups.size() == 1 && out.groups[0].kind == Surface::floor && out.faces[0].links[0] == 42);
    CHECK(out.points.size() == 3 && out.stamp == sample);
    half(face + 4, 3);
    Adapter::observe(s, 17, 0, mem);
    CHECK(!s.collision(v.stamp, out) && out.points.empty() && out.faces.empty());
    half(face + 4, 2);
    word(0x843b10, 1);
    constexpr unsigned prop = 0x843b30;
    word(prop + 96, 0x101);
    word(prop + 68, 0xfffffff0);
    Adapter::observe(s, 18, 0, mem);
    CHECK(!s.collision(v.stamp, out) && out.groups.empty());
    word(prop + 96, 0x100);
    Adapter::observe(s, 19, 0, mem);
    CHECK(s.collision(v.stamp, out));
    CHECK(!s.collision(sample, out) && out.groups.empty());
    sample = v.stamp;
    s.reset();
    CHECK(!s.collision(sample, out));
    Adapter::observe(s, 19, 0, mem);
    CHECK(!s.collision(sample, out) && s.collision(v.stamp, out));

    constexpr unsigned record = 0x788030;
    word(0x799db0, record);
    word(record + 0x148, 5);
    word(record + 0x14c, 42);
    word(record + 0x150, 40);
    word(record + 0x154, 27);
    word(record + 0x158, 9);
    word(0x79ade0, 345);
    word(0x7a2d30, 0x7a2d40);
    Adapter::observe(s, 20, 0, mem, 0);
    CHECK(v.party.size() == 1 && v.party[0].hp == 40 && v.gold == 345);
    CHECK(v.display.queued.amount == 0 && !v.display.visible.amount);
    word(0x799db4, record);
    word(0x818bd0, 33);
    word(0x818bf4, 0x5000);
    mem[0x843aaa] = 1;
    word(0x843aa0, 33);
    mem[0x84cf27] = 32;
    Adapter::observe(s, 21, 0, mem, 0);
    CHECK(v.party.empty() && !(v.available & roster) && !v.gold);
    CHECK(!v.display.visible.amount && v.display.queued.submitted == 21);
    CHECK(v.music.track == 33 && v.music.awaitingStart == true && v.music.waitingFor == 33);
    CHECK(v.events.size() == 2 && v.events[0].change == Change::stream &&
          v.events[1].change == Change::party);
    word(0x7a2d40, 4);
    Adapter::observe(s, 22, 0, mem, 4);
    CHECK(v.display.visible.submitted == 21 && v.display.visible.amount == 0 && !v.display.queued.amount);
    CHECK(v.events.empty());
    s.reset();
    Adapter::observe(s, 22, 0, mem, 4);
    CHECK(!v.display.visible.amount && v.events.empty() && v.music.track == 33);
    CHECK(!s.ship(v.stamp));

    struct TestClient final : Client {
        Stamp last{};
        Status status{};
        runtime::Port *reconnect{};
        void step(const Session &s, const Sample &input, Reply &reply) override {
            const auto &view = s.view();
            last = view.stamp;
            CHECK(input.count == 2 && input.pads[0].buttons == view.pad);
            Pad pad{0x4000, {4, 5, 6, 7}, 8, 9, true};
            status = reply.submit({last, Intent::sample, pad});
            if (reconnect) {
                reconnect->attach(nullptr);
                reconnect->attach(this);
            }
        }
    } client, other;
    runtime::Port port;
    port.open(jp);
    client.controls = true;
    port.attach(&client);
    rejects([&] { port.attach(&other); });
    Sample pads{{Pad{0x1234}}, 2};
    port.latch(100, pads, mem, false);
    CHECK(client.status == Status::accepted);
    const auto pad = port.consume();
    CHECK(pad && pad->buttons == 0x4000 && pad->axes[3] == 7 && pad->r2 == 9 && !port.consume());
    port.latch(101, pads, mem, true);
    CHECK(client.status == Status::readOnly && !port.consume());
    auto gen = client.last.generation;
    port.latch(102, pads, mem, false);
    port.reset();
    CHECK(!port.consume());
    port.latch(99, pads, mem, false);
    CHECK(client.last.generation > gen);
    client.reconnect = &port;
    port.latch(100, pads, mem, false);
    CHECK(!port.consume());
    gen = client.last.generation;
    client.reconnect = nullptr;
    port.latch(101, pads, mem, false);
    CHECK(client.last.generation > gen && port.consume());
    port.attach(nullptr);
    other.major++;
    rejects([&] { port.attach(&other); });
}
