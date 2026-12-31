// Generated fixtures only. Exercise the public readers at an actual latch.
#include "../engine/adapter.hpp"
#include "../engine/frames.hpp"
#include "../engine/bestiary.hpp"
#include "../engine/effects.hpp"
#include "../engine/topics.hpp"
#include "../engine/line.hpp"
#include "../engine/voices.hpp"
#include "../engine/travel.hpp"
#include "../engine/wild.hpp"
#include "../engine/growth.hpp"
#include "../engine/events.hpp"
#include "../engine/scenarios.hpp"
#include "../engine/stage.hpp"
#include "../engine/screen.hpp"
#include "../engine/rules.hpp"
#include "../engine/party_context.hpp"
#include "party_example.hpp"
#include "scene_data.hpp"
#include "../engine/branches.hpp"
#include <cassert>
#include <cstring>

using namespace bianca;
static constexpr Open editions[] = {
#define EDITION(lang, title, disc, elf, sector, size) {disc, elf},
#include "editions.inc"
#undef EDITION
};

namespace {
using Bytes = std::vector<uint8_t>;
void put(Bytes &m, unsigned p, uint32_t x) {
    std::memcpy(m.data() + p, &x, 4);
}
void half(Bytes &m, unsigned p, uint16_t x) {
    std::memcpy(m.data() + p, &x, 2);
}
void text(Bytes &m, unsigned p, std::string_view s) {
    std::memcpy(m.data() + p, s.data(), s.size());
    m[p + s.size()] = 0;
}

struct Fixture {
    Session session;
    Bytes m = Bytes(0x2000000);
    uint64_t frame{};
    explicit Fixture(Open edition) : session(edition) {
        put(m, 0x82d5f0, 0x72b880);
        text(m, 0x7b7840, "hill");
    }
    Stamp step() { return Adapter::observe(session, ++frame, 0, m).stamp; }
};

void frameTest(Open edition) {
    Fixture f(edition);
    auto &m = f.m;
    constexpr unsigned actor = 0x7b7b00, node = 0x9363a0, prop = 0x955360;
    constexpr unsigned sceneOwner = 0x72b880, cameraAddress = 0x81b480;
    auto real = [&](unsigned p, float n) { put(m, p, std::bit_cast<uint32_t>(n)); };
    put(m, sceneOwner + 0x520, 0x1800000);
    put(m, 0x1800000, sceneOwner);
    put(m, sceneOwner + 0x320, cameraAddress);
    put(m, sceneOwner + 0x510, 0x3a001002);
    for (auto off : {0x160, 0x164, 0x190})
        real(cameraAddress + off, 1);
    put(m, 0x7fb7b8, 2);
    for (unsigned p : {actor, actor + 992}) {
        real(p + 12, 1);
        real(p + 16, -.125f);
        real(p + 24, -1.5f);
    }
    put(m, node + 12, node);
    put(m, node + 16, sceneOwner);
    put(m, actor - 640, node);
    put(m, actor + 284, 11);
    put(m, actor + 992 - 640, prop);
    put(m, prop + 12, prop);
    put(m, prop + 16, sceneOwner);
    put(m, actor + 992 + 284, 10);
    put(m, prop + 464, 0x3f400000);
    half(m, node - 10, 2);
    real(node + 496, .25f);
    real(node + 500, .75f);
    put(m, 0x7a2d30, 0x7a2d40);
    half(m, 0x7454b2, 2);
    text(m, 0x745a7c, "Ask");
    constexpr unsigned panel = 0x72e6b0;
    for (auto off : {0x86a, 0x870, 0x872})
        half(m, panel + off, 1);
    text(m, panel + 0x108, "Choice");
    text(m, panel + 0x8b4, "Title");
    text(m, 0x7b7840, "caout1");
    constexpr unsigned strip = 0xa35b00;
    put(m, strip, 0x1000000b);
    put(m, strip + 16, 1);
    put(m, strip + 20, 0x90264000);
    put(m, strip + 24, 0x1515151e);
    put(m, strip + 32, 0x44);
    put(m, strip + 40, 0x42);
    for (unsigned i = 0; i < 4; ++i) {
        auto p = strip + 48 + 32 * i;
        for (unsigned j = 0; j < 4; ++j)
            put(m, p + j * 4, 10 + j);
        put(m, p + 16, i & 1 ? 0x9000 : 0x7000);
        put(m, p + 20, i & 2 ? 0x8e00 : 0x7200);
        put(m, p + 24, 0xfe0000);
    }
    FrameStream stream;
    auto next = [&](unsigned page) {
        Adapter::observe(f.session, ++f.frame, 0, m, page);
        return stream.capture(f.session);
    };
    assert(!stream.capture(f.session));
    auto first = next(0);
    assert(first->ready && !first->continuous && !stream.front() && first->logic.panels.size() == 1);
    assert(first->field.cast[0].attached && first->field.cast[1].attached);
    assert(first->stage.actors[0].residentCoverage == .75f);
    assert(first->stage.actors[1].propClock == 0x3f400000 && !first->stage.actors[1].residentCoverage);
    assert(first->motion[0].start == ActorMotion::Start::bind && first->queuedFlash == 0x0d0c0b0au);
    assert(!first->visibleFlash && first->motion[0].sampled == 1);
    Cursor cursor;
    unsigned events = 0;
    auto visit = [&](const Event &) { ++events; };
    assert(first->consume(cursor, visit) == Delivery::snapshot);
    text(m, 0x745a7c, "Reply");
    text(m, panel + 0x108, "Back");
    text(m, panel + 0x8b4, "Page");
    text(m, 0x8271cc, "room");
    put(m, strip + 48, 42);
    real(node + 500, .5f);
    put(m, prop + 16, 0);
    real(actor, 4);
    real(cameraAddress + 0x1a0, 6);
    auto second = next(128);
    Stage commands;
    assert(!f.session.stage(second->logic.stamp, commands));
    assert(second->continuous && second->binding == first->binding);
    assert(second->field.cast[0].attached && !second->field.cast[1].attached);
    assert(!second->motion[1].continuous && second->motion[1].instance != first->motion[1].instance);
    assert(!second->stage.actors[0].residentCoverage && !second->queuedFlash);
    assert(stream.front() == first && second->visibleFlash == first->queuedFlash);
    assert(second->motion[0].continuous && second->motion[0].pose(.5f).xyz[0] == 2);
    assert(second->motion[0].pose(.5f).facing_xz == first->field.cast[0].actor.pose.facing_xz);
    assert(second->camera(.5f)->eye[0] == 3 && second->camera(1)->eye[0] == 6);
    assert(second->consume(cursor, visit) == Delivery::events && events);
    unsigned once = events;
    assert(second->consume(cursor, visit) == Delivery::duplicate && events == once);
    auto third = next(128);
    assert(third->motion[0].sampled == 3 && third->motion[0].movedAt == 2 && !stream.span().changed);
    assert(stream.front() == first && third->visibleFlash);
    real(actor, 8);
    put(m, actor + 292, 7);
    auto fourth = next(0);
    auto span = stream.span();
    assert(span.changed && span.ticks == 2 && span.continuous && span.from == first && span.to == third);
    assert(span.motion(0).pose(.5f).xyz[0] == 2 && span.camera(.5f)->eye[0] == 3);
    assert(!span.motion(5).pose(1).valid && !fourth->visibleFlash);
    assert(fourth->motion[0].previousMove == 2 && fourth->motion[0].movedAt == 4);
    assert(fourth->motion[0].action != third->motion[0].action && fourth->motion[0].animationSince == 4);
    assert(fourth->motion[0].start == ActorMotion::Start::changed);
    assert(stream.capture(f.session) == fourth && !stream.span().changed);
    assert(fourth->consume(cursor, visit) == Delivery::snapshot && events == once);
    assert(first->logic.message.text == "Ask" && first->logic.panels[0].rows[0].text == "Choice");
    assert(first->logic.panels[0].title == "Title" && first->logic.map == "caout1");
    real(actor, 200);
    real(cameraAddress + 0x1a0, 120);
    auto jump = next(0);
    assert(!jump->motion[0].continuous && jump->motion[0].pose(0).xyz[0] == 200);
    assert(!jump->cameraContinuous && jump->camera(0)->eye[0] == 120);
    put(m, actor + 288, 7);
    auto swapped = next(128);
    assert(!swapped->motion[0].continuous && swapped->motion[0].instance != jump->motion[0].instance);
    assert(!stream.span().motion(0).continuous && stream.span().camera(0)->eye[0] == 120);
    put(m, 0x82d5f0, 0);
    put(m, 0x7a2d40, 5);
    for (int j = 0; j < 7; ++j) {
        auto gap = next(128);
        assert(!gap->ready && !gap->binding && stream.front() == jump && !stream.span().continuous);
    }
    text(m, 0x7b7840, "room");
    put(m, 0x82d5f0, sceneOwner);
    auto entered = next(128);
    assert(entered->ready && !entered->continuous && entered->binding != second->binding);
    assert(entered->motion[0].instance != swapped->motion[0].instance && stream.front() == jump);
    next(0);
    assert(stream.span().ticks > 4 && !stream.span().continuous && stream.front() == entered);
    f.session.reset();
    auto restored = next(128);
    assert(!stream.front() && !restored->continuous && restored->delivery == Delivery::snapshot);
    assert(restored->binding != entered->binding);
    stream.reset();
    assert(!stream.front() && stream.capture(f.session)->binding != restored->binding);
    // Same animation number, but the playback track restarts, then wraps.
    put(m, node + 408, 1);
    put(m, node + 412, 0x1700000);
    put(m, 0x1700000 + 28, 1);
    half(m, node + 466, 8);
    auto active = next(0);
    assert(active->motion[0].start == ActorMotion::Start::activated);
    half(m, node + 466, 1);
    auto loop = next(128);
    assert(loop->motion[0].start == ActorMotion::Start::rewind);
    assert(loop->motion[0].action != active->motion[0].action);
    assert(loop->motion[0].instance == active->motion[0].instance);
    next(512);
    assert(!stream.front() && !stream.span().to);
}

void rulesTest(Open edition) {
    Fixture f(edition);
    auto &s = f.session;
    auto &m = f.m;
    constexpr unsigned cp = 0x960000, im = 0xa10000;
    text(m, cp, "CPRA");
    put(m, cp + 4, 32);
    put(m, cp + 8, Rules::peopleBytes);
    text(m, im, "IMPR");
    put(m, im + 4, 32);
    put(m, im + 8, Rules::skillStart);
    for (unsigned i = 0; i < Rules::peopleCount; ++i)
        half(m, cp + 32 + 160 * i, i);
    put(m, 0x7047b4, cp);
    put(m, 0x7047b8, cp + 32);
    put(m, 0x7047bc, cp + Rules::peopleBytes);
    put(m, 0x7047d0, im);
    put(m, 0x7047d4, im + 32);
    put(m, 0x7047d8, im + Rules::skillStart);
    constexpr unsigned who = cp + 32 + 160 * 4, tool = im + 32 + 160 * 9,
                       spell = im + Rules::skillStart + 124 * 7;
    half(m, who + 2, 1);
    text(m, who + 4, "Tess");
    half(m, who + 16, 2);
    half(m, who + 18, 50);
    half(m, who + 38, 12);
    half(m, who + 40, 9);
    half(m, who + 64, 100);
    half(m, who + 66, 7);
    text(m, tool, "Oak");
    put(m, tool + 56, 450);
    put(m, tool + 60, 225);
    put(m, tool + 64, 1 << 12);
    half(m, tool + 68, 1);
    half(m, tool + 48, 0x4011);
    half(m, tool + 84, 0x11);
    text(m, spell, "Cold");
    half(m, spell + 22, 2);
    half(m, spell + 24, 13);
    half(m, spell + 38, 18);
    half(m, spell + 46, 3);
    half(m, spell + 48, 0x522);
    Rules book;
    auto t = f.step();
    assert(s.rules(t, book));
    assert(!book.skill(0) && !book.item(0) && !book.character(1));
    assert(!book.character(Rules::peopleCount) && !book.item(UINT32_MAX) && !book.skill(Rules::skillCount));
    {
        Growth curve;
        constexpr unsigned pack = 0x1d00000, entry = pack + 640;
        put(m, 0x704b3c, pack);
        put(m, pack, 78);
        put(m, pack + 16, 640);
        half(m, 0x6e06c0 + 2, 65535);
        assert(s.growth(t, 1, curve) && !curve.available() && !curve.threshold(2));
        assert(!s.growth(t, 4, curve));
        Bytes raw(Growth::bytes);
        raw[0] = 20;
        put(raw, 8, 12);
        put(raw, 20, 8);
        raw[24] = 4;
        for (unsigned width : {1u, 2u}) {
            text(m, entry, width == 1 ? "LZB1" : "LZW1");
            put(m, entry + 4, Growth::bytes);
            unsigned cursor = entry + 8;
            for (unsigned j = 0; j < raw.size(); j++) {
                if (j % (8 * width * width) == 0)
                    for (unsigned k = 0; k < width; ++k)
                        m[cursor++] = 255;
                m[cursor++] = raw[j];
            }
            put(m, pack + 20, cursor - entry);
            assert(s.growth(t, 4, curve) && curve.available() && curve.threshold(2) == 12 &&
                   curve.threshold(3) == 32);
            assert(curve.remaining(2, 50, 15) == 17 && !curve.remaining(2, 2, 15));
            assert(curve.gain(1, Attribute::hp, 20, 0)->increase == 3 &&
                   curve.gain(1, Attribute::hp, 20, 150000)->increase == 5);
            assert(!curve.gain(0, Attribute::strength, 0, 0) &&
                   !curve.gain(1, Attribute::luck, 1, 0)->usesDraw());
            m[entry + 8] = 0;
            put(m, entry + 8 + width, 0);
            assert(!s.growth(t, 4, curve) && !curve.available());
        }
        Supplies roster;
        roster.party.resize(1);
        roster.party[0].strength = 252;
        roster.party[0].stats.level = 7;
        roster.party[0].levelLimit = 8;
        Instruction award{};
        award.opcode = 323;
        award.operands[0] = 5;
        assert(roster.after(*Award::read(award)) == 255);
        award.opcode = 373;
        award.operands = {0, 2};
        assert(roster.after(*Award::read(award)) == 8);
        award.opcode = 322;
        award.operands[0] = 10;
        roster.casinoCoins = 9;
        roster.coinLimit = 12;
        assert(roster.after(*Award::read(award)) == 12);
    }
    auto person = book.character(4);
    assert(person && person->name == "Tess" && person->limit == 50 && person->progression.size() == 1);
    assert(person->progression[0].level == 100 && person->progression[0].skill == 7);
    auto gear = book.item(person->loadout[0]);
    assert(gear && gear->name == "Oak" && gear->buy == 450 && gear->sell == 225 &&
           gear->slot == Gear::weapon);
    assert(gear->consumable && person->equipmentMaskIncludes(*gear));
    auto skill = book.skill(7);
    assert(skill && skill->name == "Cold" && skill->battle() && !skill->field());
    assert(skill->parameters[0] == 13 && skill->mp == 3 && skill->use.affinity() == 5);
    Order o{};
    o.kind = OrderKind::skill;
    o.id = 7;
    assert(book.definition(o)->aim() == Aim::group && book.definition(o)->family() == Impact::damageHP);
    assert(impactName(book.definition(o)->family()) == "damageHP");
    assert(impactName(Impact::unknown) == "unknown" && impactName(Impact(999)) == "unknown");
    Action a{};
    a.kind = OrderKind::item;
    a.id = 9;
    assert(book.definition(a)->aim() == Aim::ally && book.definition(a)->family() == Impact::recoverHP);
    assert(enemyPlan(69).kind == OrderKind::skill && enemyPlan(69).id == 24);
    assert(enemyPlan(91).id == enemyPlan(90).id && enemyPlan(90).id == 1);
    assert(enemyPlan(118).kind == OrderKind::attack && !book.definition(enemyPlan(118)));
    assert(enemyPlan(218).kind == OrderKind::item && enemyPlan(218).id == 166);
    assert(enemyPlan(111).kind == OrderKind::merge && enemyPlan(167).kind == OrderKind::closeWagon);
    assert(enemyPlan(0xffff).kind == OrderKind::unknown && !enemyPlan(0).matches(OrderKind::unknown, {}));
    assert(randomCue(8128) == RandomCue::loseMP && randomCue(8135) == RandomCue::stopTime);
    assert(randomCue(8159) == RandomCue::horseKicks && !randomCue(8127) && !randomCue(8160));
    assert(!book.definition(OrderKind::attack, 1) && impact(-1) == Impact::unknown);
    assert(impact(66) == Impact::lowerDefense && impact(3072) == Impact::random &&
           impact(11776) == Impact::curse);
    Effect e{};
    e.result = 7875;
    e.value = 5;
    assert(impact(e) == Impact::dodge && impact(7872) == Impact::critical);
    assert(impact(8128) == Impact::randomOutcome && impact(8159) == Impact::randomOutcome);
    half(m, who + 66, Rules::skillCount);
    assert(!s.rules(f.step(), book) && !book.item(9) && !book.character(4));
    assert(person->name == "Tess" && gear->name == "Oak" && skill->name == "Cold");
    half(m, who + 66, 7);
    put(m, 0x7047d4, UINT32_MAX);
    assert(!s.rules(f.step(), book));
    put(m, 0x7047d4, im + 32);
    assert(s.rules(f.step(), book) && !s.rules(t, book) && !book.skill(7));
    assert(!book.load(std::span(m).subspan(cp, Rules::peopleBytes),
                      std::span(m).subspan(im, Rules::actionBytes - 1)));
}

void routeTest() {
    // One literal, then a copy whose input overlaps its output.
    Bytes stream(24);
    text(stream, 0, "A3DATA");
    put(stream, 16, 5);
    put(stream, 20, 4);
    stream.insert(stream.end(), {1, 'a', 238, 241});
    assert(local::inflate(stream) == Bytes(5, 'a'));
    auto fails = [](auto operation) {
        try {
            operation();
        } catch (const std::runtime_error &) {
            return true;
        }
        return false;
    };
    stream.pop_back();
    assert(fails([&] { local::inflate(stream); }));
    Bytes group(48);
    put(group, 0, 2);
    put(group, 16, 32);
    put(group, 20, 8);
    put(group, 24, 40);
    put(group, 28, 200);
    text(group, 32, "ACST");
    text(group, 40, "MSDA");
    assert(local::member(group, "ACST").size() == 8);
    assert(fails([&] { local::member(group, "MSDA"); }));
    put(group, 24, 32);
    put(group, 28, 8);
    assert(fails([&] { local::member(group, "ACST"); }));

    // The callee sets a bit. Only the taken branch may lead to the message.
    constexpr unsigned start = 16 + 288;
    Bytes data(start + 32);
    text(data, 0, "ACST");
    put(data, 12, data.size() - 16);
    text(data, 16, "dqcastdat_00004");
    put(data, 36, 288);
    for (unsigned i = 1; i < 64; ++i)
        put(data, 48 + 4 * i, UINT32_MAX);
    half(data, start, 5);
    put(data, start + 2, 25);
    half(data, start + 6, 2);
    half(data, start + 9, 8);
    put(data, start + 11, 17);
    half(data, start + 17, 33);
    put(data, start + 19, 71);
    half(data, start + 25, 9);
    half(data, start + 28, 8);
    half(data, start + 30, 8);
    Program pg;
    assert(pg.load(data));
    using R = RouteSearch::Result;
    auto route = RouteSearch::find(pg, 0, 17);
    assert(route.result == R::found && route.steps.size() == 5);
    assert(route.steps[1].pc == 25 && route.steps[2].pc == 30 && route.steps[3].taken == true);
    assert(RouteSearch::find(pg, 0, 15).result == R::noMatch);
    assert(RouteSearch::find(pg, 0, 9).result == R::invalid);
    assert(RouteSearch::find(pg, 0, 17, 2).result == R::limit);
    half(data, start + 25, 10);
    assert(pg.load(data) && RouteSearch::find(pg, 0, 17).result == R::noMatch);
    put(data, start + 2, 0);
    assert(pg.load(data) && RouteSearch::find(pg, 0, 17).result == R::limit);

    // A signed counter crosses zero and then wraps at the signed boundary.
    data.resize(start + 38);
    std::fill(data.begin() + start, data.end(), 0);
    put(data, 12, data.size() - 16);
    half(data, start, 220);
    put(data, start + 4, UINT32_MAX);
    half(data, start + 8, 221);
    half(data, start + 12, 223);
    put(data, start + 16, 0x80000000);
    half(data, start + 20, 226);
    data[start + 24] = 2;
    put(data, start + 29, 35);
    assert(pg.load(data));
    assert(pg.at(8)->variable()->after(INT32_MAX) == INT32_MIN);
    assert(RouteSearch::find(pg, 0, 33).result == R::noMatch);
    assert(RouteSearch::find(pg, 0, 35).result == R::found);
    half(data, start + 8, 384);
    assert(pg.load(data) && pg.at(8)->variable()->kind == Variable::Kind::turns);
    assert(RouteSearch::find(pg, 0, 33).result == R::found);
    assert(RouteSearch::find(pg, 0, 35).result == R::found);

    // Enable a resident, branch on presence and then remove it.
    data.resize(start + 64 + 28);
    std::fill(data.begin() + start, data.end(), 0);
    put(data, 12, data.size() - 16);
    put(data, 32, 1);
    put(data, 36, 352);
    half(data, start + 6, 1);
    constexpr auto base = start + 64;
    half(data, base, 32);
    half(data, base + 4, 27);
    put(data, base + 8, 14);
    half(data, base + 14, 56);
    half(data, base + 18, 28);
    put(data, base + 22, 12);
    assert(pg.load(data));
    assert(RouteSearch::find(pg, 0, 12).steps.size() == 5);
    assert(RouteSearch::find(pg, 0, 26).result == R::noMatch);

    Instruction i{};
    i.opcode = 39;
    i.format = "hhfff";
    i.operands[1] = 0x8001;
    i.operands[2] = std::bit_cast<unsigned>(-3.5f);
    auto event = i.objectEvent();
    assert(event && event->origin->kind == Subject::Kind::formation && event->position[0] == -3.5f);
    i.opcode = 389;
    i.operands = {51, 52, 53};
    assert(!i.variable(3) && i.variable(2)->index == 53 && !i.variable(2)->after(0));
}

void programTest(Open edition) {
    Fixture f(edition);
    auto &m = f.m;
    auto &s = f.session;
    constexpr unsigned head = 0x1000000, root = head + 16, list = 352, code = 360;
    constexpr unsigned desc = 288;
    // Two paths. One emits a line, the other sets a local bit then loops.
    Bytes data(16 + code + 47);
    constexpr unsigned base = 16, op = base + code;
    text(data, 0, "ACST");
    put(data, 12, data.size() - base);
    text(data, base, "dqcastdat_00004");
    put(data, base + 16, 1);
    put(data, base + 20, code);
    for (unsigned i = 0; i < 64; ++i)
        put(data, base + 32 + i * 4, UINT32_MAX);
    put(data, base + desc, 845);
    half(data, base + desc + 4, 2);
    half(data, base + desc + 6, 1);
    put(data, base + desc + 8, std::bit_cast<uint32_t>(3.0f));
    put(data, base + desc + 56, 1);
    put(data, base + desc + 60, list);
    put(data, base + list, 1);
    half(data, op, 2);
    half(data, op + 3, 5);
    put(data, op + 5, 17);
    half(data, op + 9, 33);
    put(data, op + 11, 76);
    half(data, op + 17, 9);
    data[op + 19] = 1;
    half(data, op + 20, 22);
    half(data, op + 22, 4);
    put(data, op + 24, 0);
    half(data, op + 28, 226);
    half(data, op + 30, 2);
    data[op + 32] = 2;
    put(data, op + 37, 9);
    half(data, op + 41, 38);
    text(data, op + 43, "inn");
    Program program;
    assert(program.load(data));
    assert(program.objects().size() == 1 && program.objects()[0].position[0] == 3);
    assert(program.entries().size() == 1 && program.entry(0)->object == 0);
    assert(program.at(9)->message() == 76 && !program.at(8));
    assert(program.at(41)->literal == "inn" && program.at(17)->flag()->writes());
    unsigned visited = 0;
    assert(program.visit(0, [&](const Instruction &) { ++visited; }) && visited == 5);
    assert(!program.visit(1, [](const Instruction &) {}));
    for (unsigned i = 0; i < data.size(); ++i)
        assert(!program.load(std::span(data).first(i)) && program.entries().empty());
    for (auto pos : {op + 5, op + 24, op + 37, base + 20, base + desc + 60, base + list + 4}) {
        auto bad = data;
        put(bad, pos, 1);
        assert(!program.load(bad) && program.instructions().empty());
    }
    for (auto pos : {op + 2, op + 46, op + 1, base + desc + 6}) {
        auto bad = data;
        bad[pos] = 255;
        assert(!program.load(bad));
    }
    // Optional marker on the placement instruction consumes exactly six bytes.
    auto placement = data;
    placement.resize(op + 50);
    put(placement, 12, placement.size() - 16);
    std::fill(placement.begin() + op, placement.end(), 0);
    half(placement, op, 201);
    half(placement, op + 42, 143);
    put(placement, op + 44, std::bit_cast<uint32_t>(7.0f));
    assert(program.load(placement) && program.at(0)->scalar(13) == 7 && program.at(48));
    half(placement, op + 42, 0);
    put(placement, op + 44, 0);
    assert(program.load(placement) && program.at(42) && !program.at(0)->scalar(13));

    ScriptObject descriptor{};
    descriptor.kind = ScriptObject::Kind::prop;
    descriptor.definition = 66;
    assert(!Resident::read(descriptor));
    descriptor.kind = ScriptObject::Kind::resident;
    auto child = Resident::read(descriptor)->appearance();
    assert(child.role == "bianca" && child.costume == "child");
    descriptor.definition = 251;
    assert(Resident::read(descriptor)->model == 301);
    descriptor.definition = 270;
    assert(Resident::read(descriptor)->model == 251);
    Choreography actor{};
    actor.asset = "h008";
    assert(actor.monsterModel() == 8);
    actor.asset = "h8x2";
    assert(!actor.monsterModel());
    actor.model = 67;
    actor.prop = true;
    assert(!actor.appearance());
    // Relocated image with one active interaction and a nested call.
    std::copy(data.begin(), data.end(), m.begin() + head);
    put(m, root + 20, root + code);
    put(m, root + desc + 60, root + list);
    put(m, 0x704d34, root + code);
    put(m, 0x84dc50, root);
    put(m, 0x84dc54, 1);
    put(m, 0x84dc58, 1);
    put(m, 0x7fb7b8, 2);
    put(m, 0x7b7b00 + 284, 11);
    put(m, 0x7b7b00 + 992 + 284, 11);
    put(m, 0x822d00 + 17256, 1);
    constexpr unsigned pathBase = 0x822d00;
    put(m, pathBase + 32, 2);
    put(m, pathBase + 52, std::bit_cast<unsigned>(12.f));
    half(m, pathBase + 138, 8 | 4 | 32);
    half(m, pathBase + 140, 12);
    half(m, pathBase + 142, 3);
    put(m, pathBase + 168, std::bit_cast<unsigned>(-6.f));
    put(m, 0x84d840 + 8, UINT32_MAX);
    put(m, 0x84d950 + 220, 1);
    put(m, 0x84d954, 76);
    constexpr unsigned frame = 0x84dc80 + 27984;
    m[frame + 5] = 1;
    m[frame + 64] = 1;
    put(m, frame + 8, 17);
    put(m, frame + 16, 9);
    constexpr unsigned pose = 0x7b7b00;
    put(m, pose + 288, 66);
    put(m, 0x6e0ff0 + 66 * 4, 0x6e0770);
    text(m, 0x6e0770, "asset_1");
    m[pose + 348] = 1;
    put(m, pose + 280, 1);
    half(m, pose + 342, 65534);
    m[pose + 347] = 3;
    put(m, pose - 624, std::bit_cast<unsigned>(.25f));
    put(m, pose - 572, std::bit_cast<unsigned>(1.25f));
    half(m, pose + 128, 4);
    half(m, pose + 164, 2);
    half(m, pose + 200, 5);
    half(m, pose + 236, 3);
    put(m, pose - 288, std::bit_cast<unsigned>(4.0f));
    put(m, pose - 288 + 12, std::bit_cast<unsigned>(1.0f));
    constexpr unsigned bodyNode = 0x9363a0;
    put(m, pose - 640, bodyNode);
    put(m, pose + 324, 64 | 16 | 4096 | 2048 | 8);
    m[pose + 345] = 31;
    m[0x704acc] = 1;
    half(m, bodyNode + 468, 1);
    put(m, pose + 300, 1);
    put(m, pose + 332, 256 | 16);
    put(m, pose - 640 + 52, std::bit_cast<unsigned>(.5f));
    put(m, pose - 640 + 40, 12);
    put(m, bodyNode + 496, std::bit_cast<unsigned>(.25f));
    constexpr unsigned clip = 0x1300000, track = 0x1310000;
    put(m, bodyNode + 408, 1);
    put(m, bodyNode + 412, track);
    put(m, bodyNode + 444, clip);
    half(m, bodyNode + 466, 12);
    put(m, clip + 48, 15);
    put(m, track + 28, 1);
    half(m, bodyNode - 10, 2);
    put(m, bodyNode + 108, std::bit_cast<unsigned>(1.f));
    put(m, 0x8e4290 + 2848, bodyNode + 48);
    for (unsigned axis = 0; axis < 3; ++axis)
        put(m, 0x6e5110 + 4 * axis, std::bit_cast<unsigned>(2.f));
    Scripts ctx;
    put(m, root + desc, 350);
    assert(s.scripts(f.step(), ctx) && !ctx.resident(0)->model);
    put(m, 0x7ae370 + 296, 1);
    half(m, 0x7ae370 + 304, 12);
    half(m, 0x788030 + 12 * 348 + 54, 10);
    half(m, 0x788030 + 12 * 348 + 56, 12);
    half(m, 0x6e5210 + 4, 67);
    assert(s.scripts(f.step(), ctx) && ctx.resident(0)->model == 67 && ctx.resident(0)->record == 12 &&
           !ctx.resident(1));
    half(m, 0x7ae370 + 304, UINT16_MAX);
    assert(s.scripts(f.step(), ctx) && !ctx.resident(0)->model);
    put(m, root + desc, 845);
    constexpr unsigned fx = 0x7fbf70;
    m[fx] = 1;
    m[fx + 612] = 1;
    half(m, fx + 36, 45);
    put(m, fx + 736, std::bit_cast<unsigned>(7.f));
    put(m, 0x704aec, 1);
    for (unsigned j = 0; j < 8; ++j)
        put(m, 0x994d90 + j * 4, j ? 0xffffffff : 1);
    put(m, 0x994d90 + 32, 7);
    put(m, 0x994d90 + 128, std::bit_cast<unsigned>(106.75f));
    put(m, 0x7f7880 + 17912, 1);
    put(m, 0x7f7880 + 17916, 1);
    put(m, 0x7f7880 + 18004, std::bit_cast<unsigned>(5.f));
    put(m, 0x704240, 3);
    put(m, 0x7057c8, 7);
    put(m, 0x818bf4, 20480);
    put(m, 0x818bd0, 5);
    put(m, 0x6d1960 + 5 * 4, 6);
    auto t = f.step();
    assert(s.scripts(t, ctx) && ctx.stamp == t && ctx.queue.size() == 1 && ctx.queue[0] == 76);
    assert(ctx.requests() && ctx.requests()->front().kind == DialogueRequest::Kind::message);
    assert(ctx.running.size() == 1 && ctx.running[0].returns()[0] == 9);
    assert(ctx.interaction() == 0 && ctx.binding(0)->actor() == 0 && ctx.objectForActor(0) == 0);
    Stage stage;
    assert(s.stage(t, stage) && stage.actors.size() == 2);
    {
        Instruction i{};
        i.opcode = 293;
        i.format = "hbf";
        i.operands = {0, 1, std::bit_cast<unsigned>(.2f)};
        assert(ModelCue::read(i)->value == -0x1.572536p-6f);
        i.opcode = 358;
        i.format = "hhf";
        i.operands = {0, 3, std::bit_cast<unsigned>(7.f)};
        auto contact = ModelCue::read(i);
        assert(contact->contactStep(8, 7) == 4 && contact->contactStep(8, 3) == 7);
        i.opcode = 396;
        i.format = "hfffs";
        assert(!ModelCue::read(i));
        i.literal = "sample";
        assert(ModelCue::read(i)->resource == "sample");
        i.opcode = 368;
        i.format = "hffffh";
        i.operands = {0, 0, 0, 0, std::bit_cast<unsigned>(-21.25f), 0};
        auto tint = ModelCue::read(i);
        assert(tint->ticks == 1 && tint->value == 106.75f);
        ModelCues::Tint x{0, 7, {1, 1, 1}, {0, .25f, 0}, 128, tint->value};
        for (int j = 0; j < 6; ++j)
            assert(x.advance());
        assert(x.ticks == 1 && x.level == 0x1.b72492p+6f);
        assert(x.advance() && !x.advance() && x.level == 106.75f && x.current[1] == .25f);
    }
    assert(stage.cues.tints.size() == 1 && stage.cues.tints[0].ticks == 7 &&
           stage.cues.tints[0].targetLevel == 106.75f);
    assert(stage.cues.attachments.size() == 1 && stage.cues.attachments[0].offset[1] == 5);
    auto *a = stage.resolve(Subject::decode(0), ctx);
    assert(a && !a->ready() && a->asset == "asset_1" && a->destination().value()[0] == 4);
    assert(a == stage.resolve(Subject::decode(0x4000 | 845), ctx));
    assert(ctx.music.playing == 5 && ctx.music.selected == 3 && ctx.music.saved == 7);
    assert(ctx.effects.size() == 1 && ctx.effects[0].loop && ctx.effects[0].active()->duration == 45);
    assert(ctx.effects[0].active()->position[0] == 7);
    Instruction signal{};
    signal.opcode = 315;
    signal.operands = {5, 65535, 10, 1};
    auto request = SoundEvent::read(signal);
    assert(request && request->outgoing == 15 && request->incoming == 10 && ctx.music.resolve(*request) == 6);
    signal.opcode = 342;
    assert(ctx.music.resolve(*SoundEvent::read(signal)) == 7);
    signal.opcode = 201;
    signal.format = "bfffffffffhb";
    signal.operands = {1, 0, 0, 0, std::bit_cast<unsigned>(90.f), 0, 0, 0, 0, 0, 60, 1};
    auto fxStep = EffectEvent::read(signal);
    assert(fxStep && fxStep->transform && fxStep->transform->duration == 60 &&
           std::abs(fxStep->transform->radians[0] - 1.57079633f) < 1e-5f);
    signal.operands[4] = UINT32_MAX;
    assert(!EffectEvent::read(signal));
    {
        using K = VisualEvent::Kind;
        Instruction i{};
        i.opcode = 135;
        i.format = "hhfffh";
        i.operands = {39, 1, 0, std::bit_cast<unsigned>(16.f), 0, 0x8003};
        auto e = VisualEvent::read(i);
        assert(e && e->key == 39 && markerKind(e->resource) == MarkerKind::exclamation &&
               e->subject->kind == Subject::Kind::formation && e->subject->id == 3 &&
               (*e->position)[1] == 16);
        i.opcode = 397;
        i.format = "hhhhfff";
        i.operands = {39, 300, 5, 7, 0, 0, 0};
        e = VisualEvent::read(i);
        assert(e && e->kind == K::emit && e->variant == 5 && e->subject->id == 7);
        i.opcode = 401;
        i.format = "hhfff";
        assert(VisualEvent::read(i)->kind == K::follow);
        i.operands[2] = UINT32_MAX;
        assert(!VisualEvent::read(i));
        i.opcode = 364;
        assert(VisualEvent::read(i)->kind == K::stop);
        i.operands[0] = 65535;
        assert(VisualEvent::read(i)->kind == K::stopAll);
        constexpr unsigned table = 0x1a00000, icon = 0x995440 + 592, pool = 0x84da90;
        half(m, 0x84da3c, 39);
        put(m, 0x84da40, 1);
        half(m, icon + 2, 2);
        put(m, icon + 112, std::bit_cast<unsigned>(4.f));
        put(m, 0x705600, table);
        put(m, table, 1);
        put(m, table + 16, 256);
        put(m, table + 256, 1);
        put(m, table + 272, 128);
        put(m, icon + 544, table + 384);
        half(m, pool, 39);
        put(m, pool + 4, 3);
        put(m, 0x98e1b0 + 12, table);
        put(m, pool + 128, table + 512);
        Scripts visual;
        assert(s.scripts(t, visual) && visual.markers.size() == 1 && visual.emitters.size() == 1);
        assert(visual.markers[0].kind() == MarkerKind::question && visual.markers[0].position[0] == 4);
        assert(visual.emitters[0].attached && !visual.emitters[0].actor && visual.emitters[0].offset);
        put(m, table + 16, 0xfffffff0);
        put(m, pool + 4, 20);
        assert(s.scripts(t, visual) && visual.markers.size() == 1 && !visual.markers[0].resource &&
               visual.emitters.empty());
        put(m, 0x84da40, UINT32_MAX);
        put(m, 0x705600, 0);
        put(m, 0x98e1b0 + 12, 0);
        assert(s.scripts(t, visual) && visual.markers.empty());
    }
    auto rpath = ctx.binding(0)->motion;
    assert(rpath && rpath->looping && rpath->groundReference && (*rpath->groundReference)[1] == -6);
    assert(rpath->next() && (*rpath->next())[0] == 3);
    rpath->duration = 0;
    assert(!rpath->next());
    assert(a->watching == 1 && a->manualLook && a->fixedFacing && !a->scriptedAnimation);
    assert(a->animationAllowed && a->animationGate && a->animationPending);
    assert(a->poses.size() == 1 && a->poses[0].variant == 4 && a->poses[0].rotation[1] == 1.25f);
    assert(a->poses[0].remaining == 2 && a->poses[0].initial == 5 && a->poses[0].elapsed == 3);
    assert(a->extraAnimationSteps == 3 && a->turnStep() == .5f);
    assert(a->animationHeld == true && !a->groundProjection);
    {
        Instruction cue{};
        cue.opcode = 69;
        cue.operands = {0, 3};
        auto v = cue.objectEvent()->controls();
        assert(v && v->fixedFacing && v->manualLook && v->animationGate == false);
        cue.operands[1] = 10;
        v = cue.objectEvent()->controls();
        assert(v && !v->fixedFacing && v->manualLook && !v->animationGate);
        cue.operands[1] = 12;
        assert(!cue.objectEvent()->controls());
        cue.opcode = 158;
        assert(Direction::read(cue)->mode == 1);
        cue.opcode = 159;
        assert(Direction::read(cue)->mode == 0);
        cue.opcode = 355;
        cue.operands = {3, 1};
        assert(Direction::read(cue)->kind == Direction::Kind::propThroughObstacle);
        assert(Direction::read(cue)->subject.id == 3 && Direction::read(cue)->mode == 1);
        assert(ctx.binding(0)->residentThroughObstacle == false);
    }
    assert(a->spin && a->spin->ticks == 12 && a->opacity == .25f && a->fade && a->fade->target == .5f);
    put(m, pose + 332, 0);
    put(m, pose + 324, 0);
    put(m, pathBase + 32, 8);
    Scripts brokenMotion;
    assert(s.scripts(t, brokenMotion) && !brokenMotion.binding(0)->motion &&
           brokenMotion.binding(0)->residentReady == false);
    put(m, pathBase + 32, 0);
    assert(a->playback && a->playback->position == 12 && !a->playback->ready());
    Instruction pending{};
    for (unsigned wait : {155u, 156u, 166u}) {
        pending.opcode = wait;
        assert(pending.predicate().source == Condition::Source::stage);
        assert(Direction::read(pending) && stage.test(pending, ctx) == false);
    }
    pending.opcode = 185;
    auto isolated = stage;
    isolated.actors[0].task = 256;
    assert(isolated.test(pending, ctx) == false);
    pending.opcode = 359;
    assert(isolated.test(pending, ctx) == true);
    isolated.actors[0].effectActive = true;
    assert(isolated.test(pending, ctx) == false);
    pending.opcode = 290;
    pending.operands[1] = 13;
    isolated.actors[0].visible = true;
    assert(isolated.test(pending, ctx) == false);
    pending.operands[1] = 12;
    assert(isolated.test(pending, ctx) == true);
    pending.opcode = 166;
    half(m, bodyNode + 466, 15);
    Stage refresh;
    assert(s.stage(t, refresh) && refresh.test(pending, ctx) == true);
    half(m, bodyNode + 466, 1);
    put(m, track + 28, 0);
    assert(s.stage(t, refresh) && refresh.test(pending, ctx) == true);
    put(m, bodyNode + 412, UINT32_MAX);
    assert(s.stage(t, refresh) && !refresh.test(pending, ctx));
    pending.opcode = 155;
    refresh.actors[0].moving = false;
    refresh.actors[0].secondary = true;
    refresh.actors[0].waitsForBoth = true;
    assert(refresh.test(pending, ctx) == false);
    pending.opcode = 156;
    assert(refresh.test(pending, ctx) == true);
    assert(!stage.resolve(Subject::decode(0x8000), ctx));
    stage.wagon = true;
    stage.actors[0].formation = 3;
    stage.actors[0].formationModel = 66;
    assert(stage.resolve(Subject::decode(0x8001), ctx) == a);
    assert(stage.resolve(Subject::decode(0xc000 | 67), ctx) == a);
    stage.actors[1].formation = 4;
    stage.actors[1].formationModel = 55;
    assert(!stage.resolve(Subject::decode(0xc000 | 67), ctx));
    assert(stage.resolve(Subject::decode(0xc000 | 66), ctx) == a);
    Instruction compare;
    compare.opcode = 243;
    compare.operands = {0xc000 | 66, 0x8001};
    assert(stage.test(compare, ctx) == true);
    compare.opcode = 244;
    assert(stage.test(compare, ctx) == false);
    compare.operands[0] = 0xc000 | 67;
    assert(!stage.test(compare, ctx));
    Cast cast;
    cast.slots = {{63, 0}, {62, -1}, {61, -1}, {66, 1}};
    cast.withWagon = true;
    assert(cast.find(Subject::decode(0xc000)) == 0);
    assert(cast.find(Subject::decode(0xc043)) == 1);
    assert(cast.find(Subject::decode(0x8001)) == 1);
    assert(cast.find(Subject::decode(0x8002)) == -1);
    cast.wardrobe.olderTwins = true;
    assert(cast.wardrobe.model(68) == 69 && cast.wardrobe.model(70) == 71);
    cast.wardrobe.era = Era::adulthood;
    cast.wardrobe.earlyOutfit = true;
    assert(cast.wardrobe.model(0) == 49 && cast.wardrobe.model(51) == 73);
    cast.wardrobe.disguise = true;
    assert(cast.wardrobe.model(64) == 122);
    stage.cast = cast;
    {
        Instruction cue{};
        cue.opcode = 416;
        cue.format = "bffffhh";
        cue.operands = {1, std::bit_cast<unsigned>(90.f), 0, 0, std::bit_cast<unsigned>(5.f), 1, 0};
        auto move = Direction::read(cue);
        assert(move && move->value == 90 && move->xyz[2] == 5);
        assert(stage.scriptSlot(move->subject, ctx) == -1 && !stage.resolve(move->subject, ctx));
        cue.operands[0] = 3;
        assert(stage.resolve(Direction::read(cue)->subject, ctx) == stage.get(1));
        cue.operands[0] = 9;
        assert(!Direction::read(cue));
        cue.opcode = 349;
        cue.format = "hf";
        assert(std::abs(*Direction::read(cue)->radiansPerTick() - 1.5707963f) < 1e-6f);
        cue.opcode = 186;
        cue.operands[1] = 5;
        assert(!Direction::read(cue));
    }
    compare.operands = {0x8002, 0xc0d5};
    assert(stage.test(compare, ctx) == false);
    compare.opcode = 243;
    assert(stage.test(compare, ctx) == true);
    assert(stage.scriptSlot(Subject::decode(0xc0d5), ctx) == -1);
    assert(!stage.resolve(Subject::decode(0xc0d5), ctx));
    stage.cast.reset();
    Instruction zone;
    zone.opcode = 74;
    zone.format = "ffffffw";
    zone.operands = {
        0, std::bit_cast<unsigned>(2.f), std::bit_cast<unsigned>(3.f), std::bit_cast<unsigned>(1.f), 0, 0};
    auto box = TriggerBox::read(zone);
    assert(box && !box->inverted && box->contains({1, 2, 3}) && box->contains({0, 0, 0}));
    assert(!box->contains({1, 2, 3.001f}) && !box->contains({1, -1, 3}));
    assert(a->visible == true && a->origin && a->size);
    auto z = zone;
    z.opcode = 175;
    z.format = "hffffffw";
    std::copy_n(zone.operands.begin(), 6, z.operands.begin() + 1);
    assert(stage.test(z, ctx) == true);
    stage.cast = cast;
    z.operands[0] = 0x8002;
    assert(stage.test(z, ctx) == true);
    stage.cast.reset();
    z.operands[0] = 0;
    stage.actors[0].visible = false;
    assert(stage.test(z, ctx) == false);
    z.opcode = 178;
    z.format = "hhfw";
    z.operands = {0, 0x8002, 0};
    assert(!stage.test(z, ctx));
    stage.actors[1].size = a->size;
    stage.actors[1].origin = {{2.5f, 2.5f, 0.f}};
    assert(stage.test(z, ctx) == true);
    stage.actors[1].origin->at(0) = 2.501f;
    assert(stage.test(z, ctx) == false);
    z.operands[2] = std::bit_cast<unsigned>(1.f);
    assert(stage.test(z, ctx) == true);
    Story bits{};
    bits.stamp = t;
    bits.banks[3441] = 4;
    Instruction door{};
    door.opcode = 137;
    door.format = "fff";
    auto doorRequest = DoorEvent::read(door);
    assert(doorRequest && doorRequest->point);
    SearchPoint edge{{0, -0.2f, 0}, 10};
    (*doorRequest->point)[1] = 24.8f;
    assert(edge.nearby(*doorRequest, "ordinary") == true);
    edge.position[1] = 0;
    (*doorRequest->point)[1] = 25;
    assert(edge.nearby(*doorRequest, "ordinary") == false && edge.nearby(*doorRequest, "cfout") == true);
    (*doorRequest->point)[1] = 100;
    assert(edge.nearby(*doorRequest, "cfout") == false);
    door.opcode = 276;
    door.format = "fffh";
    door.operands[3] = 1;
    doorRequest = DoorEvent::read(door);
    assert(doorRequest && doorRequest->kind == DoorEvent::Kind::block);
    edge.position[1] = 25;
    assert(edge.nearby(*doorRequest, "cfout") == false);
    for (unsigned op : {128u, 297u, 296u}) {
        door.opcode = op;
        edge.position[1] = 20;
        assert(edge.nearby(*DoorEvent::read(door), "cfout") == (op == 296));
        edge.position[1] = 19;
        assert(edge.nearby(*DoorEvent::read(door), "cfout") == true);
    }
    edge.position[1] = 25;
    door.opcode = 199;
    doorRequest = DoorEvent::read(door);
    assert(doorRequest && !edge.nearby(*doorRequest, "ordinary") &&
           edge.nearby(*doorRequest, "ordinary", std::array{0.f, 1.f, 0.f}) == true);
    SearchPoint point{{15, 20, 0}, 10};
    z.format = "fffw";
    z.operands = {};
    assert(point.within(z, bits) == false);
    point.position[0] = 14.99f;
    assert(point.within(z, bits) == true);
    point.bit = 11;
    assert(point.within(z, bits) == false);
    zone.opcode = 250;
    assert(TriggerBox::read(zone)->inverted);
    zone.operands[0] = std::bit_cast<unsigned>(2.f);
    assert(!TriggerBox::read(zone));
    zone.operands[0] = UINT32_MAX;
    assert(!TriggerBox::read(zone));
    Instruction move;
    move.opcode = 44;
    move.format = "hfffhh";
    move.operands = {0x8001, 0, std::bit_cast<unsigned>(-2.f), 0, 2, 3};
    auto cue = Direction::read(move);
    assert(cue && cue->xyz[1] == -2 && cue->variant == 2 && cue->mode == 3);
    assert(stage.resolve(cue->subject, ctx) == a);
    Instruction axis{};
    axis.opcode = 63;
    axis.format = "bhfffhh";
    axis.operands = {4, 0x8001, 0, 0, std::bit_cast<unsigned>(7.f), 2, 1};
    auto partial = Direction::read(axis);
    assert(partial && partial->axes == 5 && partial->subject.id == 1 && partial->mode == 1);
    assert((partial->destination({1, 2, 3}) == std::array<float, 3>{0, 2, 7}));
    axis.opcode = 65;
    axis.format = "hf";
    axis.operands[1] = std::bit_cast<unsigned>(-3.f);
    assert(Direction::read(axis)->value == -5);
    axis.opcode = 68;
    axis.operands = {1, 12, 3, 2};
    assert(std::abs(*Direction::read(axis)->radiansPerTick() + 1.57079633f) < 1e-5f);
    axis.operands[1] = 0;
    assert(!Direction::read(axis)->radiansPerTick());
    axis.opcode = 184;
    axis.operands = {1, 1, 2};
    auto fade = Direction::read(axis);
    assert(fade && fade->value == .5f && fade->duration == 60 && fade->name() == "fade");
    move.opcode = 161;
    move.format = "hh";
    move.operands[1] = 0x4000 | 845;
    assert(stage.resolve(*Direction::read(move)->other, ctx) == a);
    assert(!Direction::read(*ctx.program().at(0)));
    Story story;
    assert(!ctx.test(0, story));
    story.stamp = t;
    assert(ctx.test(0, story) == false && ctx.test(28, story) == true);
    assert(evaluate(0, ctx, story) == false && evaluate(28, ctx, story) == true);
    assert(!evaluate(9, ctx, story) && !evaluate(8, ctx, story));
    assert(ctx.program().at(0)->predicate().name == "flag-set");
    assert(condition(178).source == Condition::Source::stage);
    assert(condition(372).source == Condition::Source::supplies);
    assert(condition(372).name == "has-item-with-reserve");
    assert(!condition(9) && !condition(9999));
    for (unsigned op : {24u, 105u, 113u, 115u})
        assert(detail::fieldFlow(op, detail::fieldOperands(op)) == Flow::jumpWhen);
    story.banks[0] = 32;
    assert(ctx.test(0, story) == true && !ctx.test(17, story));
    put(m, 0x822d00 + 17256, 2);
    put(m, 0x822d00 + 192 + 184, 1);
    assert(s.scripts(f.step(), ctx) && ctx.binding(0)->actors.size() == 2 && !ctx.binding(0)->actor());
    assert(ctx.objectForActor(1) == 0 && !ctx.test(0, story));
    assert(!stage.resolve(Subject::decode(0), ctx));
    assert(!s.stage(t, stage) && stage.actors.empty());
    assert(s.stage(ctx.stamp, stage) && !stage.resolve(Subject::decode(0), ctx));
    m[pose + 348] = 0;
    m[pose + 349] = 1;
    assert(s.stage(f.step(), stage) && stage.get(0)->ready() && !stage.get(0)->destination());
    put(m, pose + 332, 8);
    assert(s.stage(f.step(), stage) && !stage.get(0)->ready());
    m[pose + 348] = 1;
    put(m, pose + 280, 19);
    assert(s.stage(f.step(), stage) && !stage.get(0)->destination());
    constexpr unsigned rootPoint = 0x900000, node = 0x901000, ride = 0x902000;
    put(m, 0x7b50a0, rootPoint);
    put(m, rootPoint, node);
    put(m, rootPoint + 240, std::bit_cast<unsigned>(5.f));
    put(m, rootPoint + 252, std::bit_cast<unsigned>(1.f));
    put(m, 0x81b430, std::bit_cast<unsigned>(1.f));
    m[0x81b67c] = 1;
    constexpr unsigned cam = 0x81b430;
    put(m, cam + 608, std::bit_cast<unsigned>(0.25f));
    put(m, cam + 624, 3);
    put(m, cam + 624 + 48, std::bit_cast<unsigned>(8.0f));
    put(m, cam + 976, std::bit_cast<unsigned>(2.f));
    constexpr unsigned label = 0x903000, face = 0x7abe10;
    text(m, label, "entry_a");
    put(m, face + 96, label);
    put(m, face + 32 + 16, std::bit_cast<unsigned>(1.f));
    put(m, face + 32 + 32 + 8, std::bit_cast<unsigned>(1.f));
    put(m, 0x7abe00, 1);
    put(m, rootPoint + 272, std::bit_cast<unsigned>(-2.f));
    put(m, 0x7058e8, node);
    put(m, node + 80, 0x8000);
    put(m, 0x7ae370, ride);
    put(m, ride + 124, 22);
    put(m, 0x81b678, 4);
    assert(s.scripts(f.step(), ctx) && ctx.triggerPoint && ctx.triggerPoint->at(0) == 5);
    assert(ctx.camera && ctx.camera->movingFocus && !ctx.camera->movingEye);
    assert(!ctx.camera->eyePath && ctx.camera->focusPath);
    auto path = *ctx.camera->focusPath;
    assert(path.at(0.5f)->at(0) == 6 && path.at(1)->at(0) == 2);
    path.eased = true;
    assert(path.at(0.25f)->at(0) < 5 && !path.at(NAN));
    put(m, cam + 624, 9);
    assert(s.scripts(f.step(), ctx) && ctx.camera && !ctx.camera->focusPath);
    Instruction angle{};
    angle.opcode = 111;
    angle.format = "hffffffb";
    angle.operands = {30, std::bit_cast<unsigned>(7.f), 0, 0, 0, std::bit_cast<unsigned>(11.f), 0, 1};
    auto pair = CameraEvent::read(angle);
    assert(pair && pair->duration == 30 && pair->eye->at(0) == 7 && pair->focus->at(1) == 11);
    angle.opcode = 106;
    angle.format = "hhfffb";
    angle.operands = {0x8001, 90, 0, 0, 0, 1};
    auto cameraTrack = CameraEvent::read(angle);
    assert(cameraTrack && cameraTrack->subject->kind == Subject::Kind::formation &&
           cameraTrack->subject->id == 1 && cameraTrack->duration == 90);
    Instruction contact{};
    contact.literal = "ENTRY";
    contact.opcode = 298;
    assert(ctx.landmarks.test(contact) == true);
    contact.opcode = 274;
    assert(ctx.landmarks.test(contact) == true);
    {
        auto &bounds = ctx.landmarks.bounds;
        assert(bounds && bounds->surfaces.empty());
        Instruction command{};
        command.opcode = 272;
        command.format = "ffffffffffffb";
        command.operands[12] = 1;
        command.operands[10] = std::bit_cast<unsigned>(8.f);
        auto add = BoundaryEvent::read(command);
        assert(add && add->quad && add->quad->vertices[3][1] == 8 && add->quad->surface == Surface::floor);
        for (unsigned j = 0; j < 10; ++j)
            assert(bounds->apply(*add));
        assert(!bounds->apply(*add) && bounds->surfaces.size() == 10);
        command.opcode = 273;
        assert(bounds->apply(*BoundaryEvent::read(command)) && bounds->surfaces.empty() && bounds->firstPass);
        command.opcode = 209;
        command.literal = "walk";
        assert(bounds->apply(*BoundaryEvent::read(command)) && !bounds->allowsExit("north_walk_2") &&
               bounds->allowsExit("way"));
        bounds->formationMask = 31;
        bounds->motionMask = 3;
        command.opcode = 239;
        assert(bounds->apply(*BoundaryEvent::read(command)) && !bounds->formationGate() &&
               bounds->motionMask == 1);
        command.opcode = 238;
        assert(bounds->apply(*BoundaryEvent::read(command)) && bounds->formationGate() &&
               bounds->motionMask == 3);
        command.opcode = 254;
        command.format = "sfff";
        command.operands[3] = std::bit_cast<unsigned>(5.f);
        assert(BoundaryEvent::read(command)->translation->at(2) == 5);
    }
    auto &contacts = ctx.landmarks;
    auto &first = contacts.contacts.at(0);
    assert(first.distance({0.25f, 3, 0.25f}) == 3 && first.distance({-3, 4, 0}) == 5);
    contacts.heading = Landmark::Point{1, 0, 0};
    assert(contacts.test(contact) == false);
    contacts.heading = Landmark::Point{};
    assert(!contacts.test(contact));
    contact.opcode = 251;
    contact.literal = "AB";
    first.destination = "ab1";
    assert(contacts.test(contact) == true);
    put(m, face + 96, 0xfffffff0);
    assert(s.scripts(f.step(), ctx) && !ctx.landmarks.test(contact));
    put(m, 0x7abe00, 0);
    assert(s.scripts(f.step(), ctx) && ctx.landmarks.test(contact) == false);
    Instruction guard{};
    auto check = [&](unsigned op, unsigned arg = 0) {
        guard.opcode = op;
        guard.operands[0] = arg;
        return ctx.conditions.test(guard);
    };
    assert(check(23, 2) == true && check(24, 3) == false && !check(23, 18));
    assert(check(104) == false && check(105) == false && check(367) == true && check(93) == true);
    assert(check(304, 22) == true && check(217) == false);
    for (unsigned op : {35u, 64u, 77u, 117u, 136u, 149u, 185u, 290u, 299u, 318u, 346u, 359u, 362u, 375u, 389u,
                        403u, 420u}) {
        assert(condition(op));
        assert(detail::fieldFlow(op, detail::fieldOperands(op)) == Flow::waitUntil);
    }
    assert(check(117) == false && check(35) == false && check(149) == false);
    assert(check(136) == true && check(375) == true && check(389) == true);
    assert(check(346) == true && !check(318, 64));
    put(m, 0x72e684, 0x72e6b0);
    put(m, 0x84da2c, 0);
    half(m, 0x7454b2, 2);
    half(m, 0x72e6b0 + 2154, 1);
    m[0x72e6b0 + 2170] = 1;
    assert(s.scripts(f.step(), ctx) && check(35) == true && check(299) == false);
    half(m, 0x7454b2, 0);
    m[0x72e6b0 + 2170] = 0;
    put(m, 0x7a2d30, 0x7a2d40);
    put(m, 0x7a2d40, 6);
    put(m, 0x7a2d44, std::bit_cast<unsigned>(128.f));
    put(m, 0x7a2d48, std::bit_cast<unsigned>(128.f / 3.f));
    {
        Screen screen;
        auto mark = f.step();
        assert(s.screen(mark, screen) && screen.transition && screen.tint);
        assert(screen.transition->next().level == 0x1.555556p+6f);
        Instruction fade{};
        fade.opcode = 146;
        fade.operands[0] = 4;
        auto flash = screen.transition->requested(*ScreenChange::read(fade));
        assert(flash && flash->next().phase == Transition::Phase::white);
        fade.opcode = 148;
        auto release = flash->next().requested(*ScreenChange::read(fade));
        assert(release && release->next().level == 96 &&
               release->next().phase == Transition::Phase::fromWhite);
        fade.opcode = 270;
        fade.operands = {180, 0, 25, 122, 0};
        auto a = screen.tint->requested(*ScreenChange::read(fade));
        assert(a && a->alpha() == 0 && a->next().alpha() == 128);
        fade.opcode = 271;
        fade.operands = {0, 7};
        auto b = a->next().requested(*ScreenChange::read(fade));
        assert(b && b->color == a->color && b->next().alpha() == 109);
        for (unsigned k = 0; k < 7; ++k)
            *b = b->next();
        assert(b->busy() && !b->next().busy());
        put(m, 0x935f54, 38401);
        assert(s.screen(f.step(), screen) && screen.transition && !screen.tint);
        assert(!s.screen(mark, screen) && !screen.transition && !screen.tint);
        put(m, 0x935f54, 0);
    }
    assert(s.scripts(f.step(), ctx) && check(299) == true && check(149) == true && check(136) == false);
    put(m, 0x7a2d40, 0);
    put(m, 0x84da2c, 1);
    put(m, 0x704abc, 1);
    put(m, rootPoint + 308, 0x4001);
    assert(s.scripts(f.step(), ctx) && check(362) == false);
    put(m, rootPoint + 308, 0x4009);
    assert(s.scripts(f.step(), ctx) && check(362) == true);
    put(m, ride + 124, 2);
    assert(s.scripts(f.step(), ctx) && check(362) == false);
    put(m, rootPoint + 308, 0);
    guard.operands[1] = 1;
    assert(check(346) == false);
    half(m, node + 84, 8192);
    assert(s.scripts(f.step(), ctx) && check(346) == true);
    guard.operands[1] = 0;
    put(m, node + 408, 1);
    put(m, ride + 124, 7);
    put(m, 0x81b678, 5);
    m[0x84da36] = 1;
    assert(s.scripts(f.step(), ctx) && check(23, 2) == false && check(24, 16) == false);
    put(m, rootPoint + 308, 1);
    assert(s.scripts(f.step(), ctx) && check(24, 16) == true && check(105) == true && check(217) == true);
    assert(check(367) == false && check(23, 15) == false);
    put(m, 0x7058e8, 0xfffffff0);
    assert(s.scripts(f.step(), ctx) && !check(23, 2));
    put(m, node, ride);
    put(m, ride + 544, std::bit_cast<unsigned>(-3.f));
    put(m, ride + 556, std::bit_cast<unsigned>(1.f));
    assert(s.scripts(f.step(), ctx) && ctx.triggerPoint && ctx.triggerPoint->at(0) == -3);
    put(m, node, UINT32_MAX);
    assert(s.scripts(f.step(), ctx) && !ctx.triggerPoint);
    put(m, root + code + 11, 78);
    assert(s.scripts(f.step(), ctx) && ctx.program().at(9)->message() == 78);
    assert(!s.scripts(t, ctx) && !ctx.stamp.generation && ctx.program().entries().empty());
    for (auto pos :
         {frame + 16, frame + 8, frame + 12, root + 20, 0x84dc50u, 0x84d950u + 220, 0x84dc80u + 1284}) {
        auto saved = m;
        put(m, pos, UINT32_MAX);
        assert(!s.scripts(f.step(), ctx) && ctx.running.empty());
        m.swap(saved);
    }
    m[frame + 64] = 12;
    assert(!s.scripts(f.step(), ctx));
    m[frame + 64] = 0;
    assert(s.scripts(f.step(), ctx));
    s.reset();
    assert(!s.scripts(ctx.stamp, ctx) && !ctx.stamp.generation);
}

void initStory(Bytes &m);
void reactionTest(Open edition) {
    Fixture f(edition);
    auto &m = f.m;
    auto &s = f.session;
    constexpr unsigned root = 0x1000000, code = root + 288;
    text(m, root - 16, "ACST");
    put(m, root - 4, 288 + 32);
    text(m, root, "dqcastdat_00004");
    put(m, root + 20, code);
    for (unsigned i = 0; i < 64; ++i)
        put(m, root + 32 + i * 4, UINT32_MAX);
    put(m, root + 160, 0);
    put(m, root + 164, 14);
    put(m, 0x84dc50, root);
    put(m, 0x704d34, code);
    for (unsigned i : {0u, 6u}) {
        half(m, code + i, i == 0 ? 236 : 237);
        half(m, code + i + 2, 0xc000 + 68);
        half(m, code + i + 4, 3);
    }
    half(m, code + 14, 235);
    half(m, code + 16, 3);
    put(m, code + 18, 24);
    half(m, code + 24, 33);
    put(m, code + 26, 71);
    constexpr unsigned common = 0x84dc80 + 27912, queue = 0x9355d0;
    half(m, queue + 2420, 3);
    put(m, queue, 1);
    half(m, queue + 4, 67);
    half(m, queue + 6, 9);
    put(m, queue + 1204, 1);
    half(m, queue + 1208, 68);
    half(m, queue + 1210, 3);
    m[queue + 2422] = 1;
    put(m, queue + 2416, 2);
    Scripts ctx;
    assert(s.scripts(f.step(), ctx) && !ctx.selectedReaction());
    assert(ctx.reactions().refresh() == 0 && ctx.reactions().dispatch() == 14);
    assert(ctx.conversation && ctx.conversation->contextual && ctx.conversation->uses == 2);
    {
        using K = ReactionEvent::Kind;
        using R = Conversation::Result;
        auto preview = *ctx.conversation;
        assert(preview.stamp == ctx.stamp && preview.canRefresh());
        preview.filterByParty = true;
        Supplies team{};
        ReactionEvent child{K::contextual, 12, 66};
        assert(preview.apply(child, team) == R::unavailable);
        team.stamp = ctx.stamp;
        team.guestModels = {88, 65535};
        team.party.resize(1);
        team.party.front().appearance = 67;
        assert(preview.apply(child, team) == R::absent);
        team.active = 1;
        assert(preview.apply(child, team) == R::fallen);
        team.party.front().stats.hp = 1;
        assert(preview.apply(child, team) == R::added);
        assert(preview.topic(67, 0) == 12 && preview.topic(67, 1) == 9 && preview.topic(69, 0) == 3);
        assert(preview.apply({K::offer, 12, 52}, team) == R::added);
        assert(preview.apply(child, team) == R::added);
        assert(preview.apply({K::remove, 12}, team) == R::removed);
        assert(preview.options.size() == 3 && preview.topic(66, 0) == 12);
        preview.uses = 3;
        assert(!preview.beginRefresh());
        preview.step = preview.refreshed = 0xfffffff8;
        assert(!preview.advance(15) && preview.advance(1));
        assert(preview.options.size() == 1 && preview.options[0].key == 9 && !preview.uses);
        assert(preview.beginRefresh() && preview.options.empty());
        preview.options.resize(300, {12, 67, false});
        assert(preview.apply({K::offer, 2, 67}, team) == R::full);
        assert(preview.apply(child, team) == R::added && preview.options.size() == 301);
        assert(preview.apply({K::clear}, team) == R::cleared && preview.options.size() == 300);
    }
    auto &opts = ctx.conversation->options;
    assert(opts.size() == 2 && opts[0].contextual && opts[0].key == 3 && opts[1].model == 67);
    {
        using T = TopicHistory;
        constexpr unsigned rows = 0x91e190 + 14096;
        text(m, 0x8271cc, "hill");
        text(m, 0x6e6fb8, "pool");
        text(m, 0x6e6fb0, "field");
        for (unsigned i = 0; i < 600; ++i)
            put(m, rows + 32 * i + 2, UINT32_MAX);
        half(m, rows + 2, 3);
        half(m, rows + 4, 6);
        half(m, rows + 6, 1);
        put(m, rows + 8, 1);
        text(m, rows + 12, "hill");
        T history;
        auto stamp = f.step();
        assert(s.topics(stamp, history) && history.records.size() == 1 && s.scripts(stamp, ctx));
        Supplies team{};
        team.stamp = stamp;
        team.party.resize(2);
        team.active = 2;
        team.party[0].character = 6;
        team.party[1].character = 10;
        team.appearances[6] = 69;
        team.appearances[2] = 67;
        Story flags{};
        flags.stamp = stamp;
        auto pass = ctx.refreshTopics(flags, team);
        assert(pass && pass->attempts.size() == 2 && pass->guards.empty() && pass->writes.empty());
        assert(pass->offers.options.size() == 3 && pass->offers.options.back().key == 3);
        assert(ctx.conversation->options.size() == 2 && ctx.conversation->options.back().key == 9);
        auto talk = *ctx.conversation;
        auto pick = history.preview(talk, team);
        assert(pick && pick->candidates.size() == 1 && pick->pick(0)->key == 9);
        history.records[0].uses = 0;
        pick = history.preview(talk, team);
        assert(pick && pick->pick(0)->key == 3 && !history.records[0].active);
        talk.options = {{9, 67, false}, {500, 66, false}, {5, 68, false}};
        pick = history.preview(talk, team);
        assert(pick && pick->candidates.size() == 2 && pick->pick(1)->scope == T::Scope::shared);
        assert(pick->pick(0x1000000)->key == 9);
        talk.uses = 3;
        pick = history.preview(talk, team);
        assert(pick && pick->candidates.empty() && !pick->pick(0));
        ++team.stamp.sequence;
        assert(!history.preview(talk, team));
        // A host can attach an authored page to the current pool without
        // consuming a draw, an offer, a party use or the game's input.
        initStory(m);
        put(m, 0x7b7804, 3);
        put(m, 0x7fb7b8, 1);
        put(m, 0x799df0, 1);
        put(m, 0x799df4, 1);
        put(m, 0x799db0, 0x788030);
        half(m, 0x788030 + 54, 6);
        half(m, 0x6e5210 + 12, 69);
        put(m, 0x788030 + 328, 2);
        put(m, 0x788030 + 332, 20);
        put(m, 0x788030 + 336, 10);
        half(m, rows + 6, 0);
        auto current = f.step();
        const auto before = m;
        auto pool = party::responsesAt(s, current);
        assert(pool && pool->contains(s, "hill", 3, Character::son));
        assert(!pool->contains(s, "hill", 3, Character::daughter));
        assert(!pool->contains(s, "pier", 3, Character::son));
        assert(!pool->contains(s, "hill", 9, Character::son));
        party::Party extra;
        extra.install(example::packs());
        assert(extra.join("guild.scout"));
        const std::array rules{party::Condition{"route.open", {}, Character::son}};
        assert(party::beginAt(extra, s, current, rules) && extra.reading()->id == "route.trail");
        extra.cancel();
        assert(m == before && extra.history(party::Language::en).empty());
        half(m, rows + 6, 3);
        // A key present in both lists has two independent use counts.
        auto ordinary = party::responsesAt(s, f.step());
        assert(ordinary && ordinary->contains(s, "hill", 3, Character::son));
        constexpr auto second = rows + 300 * 32;
        std::copy_n(m.begin() + rows, 32, m.begin() + second);
        put(m, second + 8, 0);
        auto spent = party::responsesAt(s, f.step());
        assert(spent && spent->known.empty());
        assert(!pool->contains(s, "hill", 3, Character::son) && !party::responsesAt(s, current));
        half(m, rows + 6, 0);
        half(m, code + 8, 0xc000 + 70);
        auto ambiguous = party::responsesAt(s, f.step());
        assert(ambiguous && ambiguous->known.empty());
        half(m, code + 8, 0xc000 + 68);
        half(m, 0x7451f8, 1);
        assert(!party::responsesAt(s, f.step()));
        half(m, 0x7451f8, 0);
        half(m, rows + 6, 4);
        assert(!party::responsesAt(s, f.step()));
        assert(!s.topics(f.step(), history) && history.records.empty());
        assert(!s.topics(stamp, history));
    }
    m[common + 5] = 1;
    put(m, common + 8, 24);
    put(m, common + 12, 14);
    assert(s.scripts(f.step(), ctx));
    auto *r = ctx.selectedReaction();
    assert(r && r->companion() == Character::son && !r->guest() && r->offers.size() == 2);
    assert(r->offers[1].contextual && r->target == 24 && ctx.program().at(24)->message() == 71);
    // A new image at the old address must invalidate the index. Refuse
    // ambiguous ownership without losing unrelated script observations.
    half(m, code + 8, 0xc000 + 70);
    put(m, queue, 301);
    assert(s.scripts(f.step(), ctx) && !ctx.conversation);
    assert(ctx.selectedReaction() && !ctx.selectedReaction()->model());
    half(m, queue + 2420, 9);
    assert(s.scripts(f.step(), ctx) && !ctx.selectedReaction());
    half(m, queue + 2420, 3);
    put(m, common + 12, 0);
    assert(s.scripts(f.step(), ctx) && !ctx.selectedReaction());
    // A local write guards a later offer. The preview must keep it
    // private and never publish a partial list for an invalid route.
    put(m, queue, 1);
    half(m, code, 9);
    m[code + 2] = 1;
    half(m, code + 3, 14);
    half(m, code + 5, 3);
    m[code + 7] = 1;
    half(m, code + 8, 14);
    put(m, code + 10, 22);
    half(m, code + 14, 236);
    half(m, code + 16, 67);
    half(m, code + 18, 4);
    half(m, code + 20, 0);
    Story flags{};
    Supplies team{};
    flags.active = 2;
    auto take = [&] {
        flags.stamp = team.stamp = f.step();
        assert(s.scripts(flags.stamp, ctx));
        return ctx.refreshTopics(flags, team);
    };
    auto pass = take();
    assert(pass && pass->writes.size() == 1 && pass->guards.size() == 1 && !pass->guards[0].matched);
    assert(pass->offers.options.back().key == 4 && !*flags.bit(1, 14, 2));
    assert(pass->writes[0].apply(flags) && *flags.bit(1, 14, 2) && !*flags.bit(1, 14, 0));
    half(m, code + 5, 2);
    assert(take()->attempts.empty());
    ++team.stamp.sequence;
    assert(!ctx.refreshTopics(flags, team));
    put(m, code + 10, 0);
    assert(!take());
    half(m, code, 33);
    put(m, code + 2, 1);
    half(m, code + 6, 0);
    half(m, code + 8, 0);
    put(m, code + 10, 0);
    assert(!take());
    s.reset();
    assert(!s.scripts(ctx.stamp, ctx) && ctx.reactions().entries().empty());
}

void servicesTest(Open edition) {
    Fixture f(edition);
    auto &m = f.m;
    constexpr auto b = Merchants::address;
    for (unsigned j = 0; j < 27; j++) {
        m[b + 6 * j] = 'a';
        m[b + 6 * j + 1] = uint8_t('a' + j % 26);
        half(m, b + 6 * j + 4, 10 + j);
    }
    m[b + 162] = m[b + 163] = 'X';
    for (unsigned j = 0; j < 52; j++) {
        auto p = b + 0xe0 + j * 11;
        m[p] = uint8_t(j % 26);
        m[p + 1] = j >= 26 ? 6 : 1;
        m[p + 2] = 2;
        m[p + 3] = uint8_t(j + 1);
    }
    m[b + 0xe0 + 52 * 11] = 255;
    for (unsigned p : {b + 0x330, b + 0x370}) {
        put(m, p, 8);
        put(m, p + 4, 14);
        put(m, p + 8, 0xffffffffu);
    }
    Merchants shops;
    auto &s = f.session;
    auto t = f.step();
    assert(s.merchants(t, shops));
    assert(shops.room("aain", Era::childhood, 2) == 20 && shops.room("aain", Era::adulthood, 2) == 36);
    assert(shops.room("aw", Era::secondGeneration, 5) == 32 && !shops.room("xy", Era::childhood, 1));
    auto row = shops.stock(Service{0, 2, Service::items});
    assert(row && row->find(3) && !row->find(29));
    assert(shops.stock({2, 2, Service::items})->find(29));
    assert(shops.stock({1, 2, Service::medalPrizes})->find(8)->cost == 14 &&
           !shops.stock({1, 2, Service::church}));
    f.step();
    assert(!s.merchants(t, shops) && !shops.available);
    m[b + 0xe0 + 4] = 0;
    m[b + 0xe0 + 5] = 2;
    assert(!s.merchants(f.step(), shops));
    uint32_t sequence[]{0xfffffffd, 1, 62, 0xfffffffe, 2, 3, 5, 0xffffffff};
    auto a = QueuedDialogue::parse(sequence);
    assert(a && a->size() == 4 && a->at(1).word == 62 && a->at(2).service->kind == Service::church);
    assert(!QueuedDialogue::parse(std::span(sequence, 6)));
    sequence[6] = 19;
    assert(!QueuedDialogue::parse(sequence));
    sequence[0] = 0xffffffff;
    assert(!QueuedDialogue::parse(sequence));
    Instruction cmd{};
    cmd.opcode = 261;
    cmd.operands = {65535, 65534};
    auto pos = DialogueEvent::read(cmd);
    assert(pos && pos->x == 16 && pos->y == 154);
}

void suppliesTest(Open edition) {
    Fixture f(edition);
    auto &m = f.m;
    auto &s = f.session;
    put(m, 0x799df0, 2);
    put(m, 0x799df4, 1);
    for (unsigned i : {0u, 2u}) {
        auto p = 0x788030 + 348 * i;
        put(m, 0x799db0 + 2 * i, p);
        half(m, p + 54, i);
        half(m, p + 56, i);
        put(m, p + 328, 2);
        put(m, p + 332, 20);
        put(m, p + 336, 10);
        half(m, p + 264, i + 1);
        half(m, p + 288, 1);
    }
    half(m, 0x6e5214, 67);
    half(m, 0x79ae06, 233);
    half(m, 0x79ae06 + 520, 2);
    Supplies supplies;
    auto t = f.step();
    assert(s.supplies(t, supplies));
    assert(!supplies.museum);
    {
        Fixture preview(edition);
        auto &copy = preview.m;
        copy = m;
        put(copy, 0x799df8, 2);
        put(copy, 0x799dd0, 0x788030 + 348 * 2);
        put(copy, 0x799dd4, 0x788030);
        Supplies check;
        assert(preview.session.supplies(preview.step(), check) && check.savedOrder);
        assert(check.savedOrder->records[0] == 2 && check.savedOrder->active == 2);
        put(copy, 0x799dd4, 0x788030 + 348 * 2);
        check = {};
        assert(preview.session.supplies(preview.step(), check) && !check.savedOrder);
    }
    assert(supplies.active == 1 && supplies.member(2)->wearing(Gear::weapon) == 3);
    assert(!supplies.savedOrder);
    {
        Instruction i{};
        i.opcode = 283;
        i.operands[0] = 23;
        auto cue = std::get<AmbientCue>(fieldEvent(i));
        assert(cue.kind == AmbientCue::Kind::seasons);
        Atmosphere::Seasons seq{};
        for (unsigned n = 0; n < 2582; ++n) {
            assert(seq.advance() == (n == 1270));
            if (n == 900 || n == 1760)
                assert(seq.count == 100);
            if (n == 1210 || n == 2560)
                assert(!seq.count);
        }
        assert(seq.second && seq.tick == 2580 && !seq.count);
        i.operands[0] = 1;
        Atmosphere observed{};
        assert(!observed.canStart(*AmbientCue::read(i)));
        observed.preset = 1;
        assert(observed.canStart(*AmbientCue::read(i)));
        i.opcode = 301;
        i.format = "bbfff";
        i.operands = {2, 3, 0, 0, 0};
        cue = *AmbientCue::read(i);
        assert(cue.resource == 12 && cue.slot == 2 && (*cue.direction())[0] == -.6f);
        i.operands[0] = 4;
        assert(!AmbientCue::read(i));
        i.opcode = 291;
        i.format = "fffh";
        i.operands = {0, 0, 0, 384};
        assert(AmbientCue::read(i)->ticks == -128);
        i.opcode = 300;
        i.format = "ff";
        i.operands = {std::bit_cast<unsigned>(1.5f), std::bit_cast<unsigned>(.75f)};
        cue = *AmbientCue::read(i);
        Atmosphere::Light pulse{cue.power, cue.decay};
        assert(pulse.advance() == 1 && pulse.advance() == .25f && pulse.advance() == 0);
    }
    {
        Instruction i{};
        i.opcode = 413;
        constexpr char last[] = "20312";
        for (unsigned j = 0; j < 5; ++j) {
            i.operands[0] = j;
            auto cmd = FieldCommand::read(i);
            assert(cmd && cmd->variantKey("room_0")->back() == last[j] && !cmd->variantKey("bad"));
        }
        i.opcode = 269;
        i.operands = {0};
        assert(FieldCommand::read(i)->applyControl(2) == 18);
        i.operands[0] = 1;
        assert(FieldCommand::read(i)->applyControl(18) == 2);
        i.opcode = 326;
        i.format = "f";
        i.operands[0] = std::bit_cast<unsigned>(1.5f);
        assert(FieldCommand::read(i)->acceleration == .6f);
        i.operands[0] = 0x7fc00000;
        assert(!FieldCommand::read(i));
        i.opcode = 402;
        auto cmd = FieldCommand::read(i);
        assert(cmd && !cmd->followers({}, 1) && !cmd->followers({}, 17));
        auto fade = cmd->followers({0, 1, 0}, 4);
        assert(fade && fade->appearing == 0 && fade->approaching == 14 && fade->radius == 12);
    }
    {
        Instruction i{};
        i.opcode = 411;
        i.operands = {3, 15};
        auto name = ItemDisplay::read(i);
        assert(name && name->holderNameSource(supplies) == supplies.member(2));
        i.operands[0] = 19;
        assert(ItemDisplay::read(i)->holderNameSource(supplies) == &supplies.party.front());
        i.operands[1] = 16;
        assert(!ItemDisplay::read(i));
        i.opcode = 386;
        i.format = "hfffhhbb";
        i.operands = {3, 0, std::bit_cast<unsigned>(7.f), 0, 2, 65535, 1, 0};
        auto shown = ItemDisplay::read(i);
        assert(shown && shown->deferred && !shown->chime && shown->ticks == 60 && shown->offset[1] == 7 &&
               !shown->holderNameSource(supplies));
        i.opcode = 418;
        assert(ItemDisplay::read(i)->kind == ItemDisplay::Kind::weapon);
        i.operands[3] = 0x7f800000;
        assert(!ItemDisplay::read(i));
        i.opcode = 370;
        i.format = "hf";
        i.operands = {2, std::bit_cast<unsigned>(-3.f)};
        auto launch = Direction::read(i);
        assert(launch && launch->value == -5 && launch->secondary[1] == .6f);
        i.opcode = 404;
        i.format = "hffffff";
        i.operands[6] = std::bit_cast<unsigned>(2.f);
        auto vectors = Direction::read(i);
        assert(vectors && vectors->xyz[0] == -3 && vectors->secondary[2] == 2);
        i.opcode = 360;
        i.operands[1] = 0;
        assert(Direction::read(i)->kind == Direction::Kind::resumeMotion);
    }
    {
        auto local = supplies;
        Instruction i{};
        i.opcode = 283;
        auto choose = [&](unsigned n) {
            i.operands[0] = n;
            auto r = Routine::read(i);
            assert(r && !r->name().empty());
            return *r;
        };
        assert(choose(4).menuPage() == 46);
        auto resume = choose(29);
        assert(resume.menuPage() == 47 && resume.writes().size() == 3 && resume.writes()[2].bit == 920);
        assert(choose(12).writes()[0].bit == 16);
        assert(choose(9).writes().empty());
        assert(choose(10).order(local)->active == 2);
        local.scene.order = choose(30).order(local);
        std::reverse(local.party.begin(), local.party.end());
        assert(choose(20).order(local)->records[0] == 0);
        assert(choose(31).order(local)->records[1] == 2);
        assert(!choose(21).order(local));
        Story route{};
        route.stamp = local.stamp;
        assert(choose(21).order(local, &route)->records[1] == 2);
        route.banks[206 / 8] |= 1u << (206 % 8);
        assert(choose(21).order(local, &route)->records[1] == 5);
        ++route.stamp.tick;
        assert(!choose(21).order(local, &route));
        auto &p = local.party.front();
        assert(Routine::retainedGear(p)[0] == 3);
        p.status = 4;
        p.stats.hp = 1;
        p.stats.maxMp = 0;
        assert(choose(19).status(local, 0) == 132);
        p.stats.maxMp = 1;
        assert(choose(19).status(local, 0) == 260 && choose(39).status(local, 0) == 0);
        p.stats.hp = 0;
        assert(choose(19).status(local, 0) == 4);
        p.character = 17;
        local.active = 3;
        local.party.push_back(Carrier{});
        local.party.back().stats.record = 9;
        local.party.back().character = 18;
        auto rear = choose(22).order(local);
        assert(rear && rear->active == 1 && rear->records[2] == 2);
        assert(Routine::retainedMonsters(local) == std::vector<uint16_t>{9});
        i.operands[0] = 65535;
        assert(!Routine::read(i));
    }
    {
        auto local = supplies;
        local.hasWagon = true;
        std::reverse(local.party.begin(), local.party.end());
        Instruction i{};
        i.opcode = 258;
        i.operands[0] = 1;
        auto event = FormationEvent::read(i);
        assert(event && event->sizeToGroup && !event->solo);
        auto order = local.arrange(*event, Era::childhood);
        assert(order && order->active == 2 && order->size == 2 && order->records[0] == 0);
        local.party[0].character = 16;
        assert(local.arrange(*event, Era::childhood)->active == 2);
        assert(local.arrange(*event, Era::adulthood)->active == 1);
        local.party[0].character = 2;
        local.party[0].stats.hp = 0;
        i.operands[0] = 4;
        event = FormationEvent::read(i);
        assert(event && local.arrange(*event, Era::adulthood)->records[0] == 0);
        assert(local.party.front().stats.record == 2);
        i.opcode = 347;
        i.operands = {0, 2};
        assert(local.arrange(*FormationEvent::read(i), Era::childhood)->active == 2);
        i.operands[0] = 6;
        assert(!FormationEvent::read(i));
    }
    assert(supplies.count(3) == 1 && !supplies.count(3, false));
    assert(supplies.count(233) == 2 && !supplies.count(232));
    {
        Instruction i{};
        i.opcode = 61;
        i.operands = {1, 3};
        auto jr = RosterEvent::read(i);
        assert(jr && jr->object == 1 && jr->rank == 3 && !jr->model);
        i.opcode = 230;
        i.operands = {0xc002, 1, 1};
        auto order = RosterEvent::read(i);
        assert(order && order->model == 2 && order->rank == 1 && order->deferred);
        i.opcode = 295;
        i.operands = {4, 157};
        auto gift = ItemEvent::read(i);
        assert(gift && gift->parameter == 4 && gift->id == 157 &&
               gift->kind == ItemEvent::Kind::grantAndEquip);
        i.opcode = 211;
        auto tax = *GoldEvent::read(i);
        assert(tax.after(101, 200, false) == 51 && tax.after(101, 200, true) == 50);
        i.opcode = 210;
        i.operands = {uint32_t(-21)};
        assert(GoldEvent::read(i)->after(10, 100, false) == 0);
        i.operands = {21};
        assert(GoldEvent::read(i)->after(98, 100, false) == 100);
        auto copy = supplies;
        auto &b = copy.party.at(1).stats;
        b.maxMp = 6;
        b.mp = 2;
        i.opcode = 219;
        i.operands = {0, 2, 2};
        auto group = *Recovery::read(i);
        assert(copy.preview(group, 0)->hp == 5 && copy.preview(group, 1)->hp == 10 &&
               !copy.preview(group, 2));
        i.operands[0] = 1;
        assert(copy.preview(*Recovery::read(i), 1)->mp == 1);
        i.opcode = 214;
        i.operands = {0xc043, 0, 7};
        assert(copy.preview(*Recovery::read(i), 1)->hp == 1);
        b.hp = 0;
        assert(!copy.preview(*Recovery::read(i), 1)->hp);
        i.operands[2] = 8;
        assert(!Recovery::read(i));
        i.opcode = 215;
        assert(!copy.preview(*Recovery::read(i), 1)->hp);
        i.opcode = 216;
        i.operands = {1, 0};
        auto revival = *Recovery::read(i);
        assert(copy.preview(revival, 1)->hp == 20 && copy.preview(revival, 1)->mp == 6);
        assert(!b.hp && b.mp == 2);
    }
    auto test = [&](unsigned op, unsigned id, unsigned a = 0, unsigned b = 0) {
        Instruction i;
        i.opcode = op;
        i.operands = {id, a, b};
        return supplies.test(i);
    };
    assert(!test(308, 0));
    Exhibition e{};
    for (unsigned j = 0; j < e.catalog.size(); ++j)
        e.catalog[j] = {uint16_t(219 + j), 1, 16, 2, 2};
    e.floors[0][0] = 219;
    e.floors[1][0] = 219;
    e.floors[2][0] = 219;
    auto estimate = e.assess();
    assert(estimate && estimate->score == 21 && estimate->count == 3 && estimate->distinct == 1);
    e.floors = {};
    for (unsigned j = 0; j < 26; ++j)
        e.floors[1 + j / 12][j % 12] = e.catalog[j].item;
    estimate = e.assess();
    assert(estimate && estimate->rank() == 5 && estimate->completeDisplay());
    e.floors[3][0] = 219;
    assert(!e.assess()->completeDisplay());
    e.floors[3][0] = 1;
    assert(!e.assess());
    e.floors = {};
    for (unsigned j = 0; j < 21; ++j)
        e.floors[1 + j / 12][j % 12] = 235;
    supplies.museum = e;
    assert(test(310, 0) == false && test(309, 0) == true && test(308, 0) == false);
    supplies.museum->rating = 2;
    assert(test(310, 0) == true && test(311, 0) == false);
    assert(!test(390, 0));
    assert(test(247, 0) == true && test(257, 0) == false && test(405, 0) == false);
    assert(!test(419, 3) && test(419, 0) == false && test(260, 0) == false);
    assert(test(379, 1, 67) == false);
    auto snapshot = supplies;
    snapshot.party[0].character = 16;
    assert(snapshot.anyLiving(true, false) && !snapshot.anyLiving(false, false) &&
           snapshot.anyLiving(false, true));
    snapshot.guestModels[0] = 117;
    assert(snapshot.accompanies(117, false, false));
    Instruction named{};
    named.opcode = 399;
    named.literal = "AB";
    snapshot.party[0].stats.name = "AB\x81\x96";
    assert(snapshot.test(named) == true);
    named.literal = "CD";
    assert(snapshot.test(named) == false);
    assert(test(192, 232) == true && test(193, 232) == false);
    assert(test(192, 3) == false && test(194, 0xc000, 1) == true);
    assert(test(195, 0xc000, 233) == true && !test(195, 0xc04a, 1));
    assert(!test(196, 1) && !test(197, 1) && !test(198, 1));
    assert(test(245, 0, 4, 1) == true && test(245, 1, 1, 2) == true && !test(245, 1, 5, 1));
    assert(test(229, 0xc042) == false && test(229, 0xc042, 1) == true);
    assert(test(289, 0) == true && test(288, 0) == false);
    assert(test(212, 0, 4) == true && test(213, 0, 0) == true && test(213, 0, 1) == true);
    assert(test(212, 0, 1) == false && test(212, 0, 2) == false && test(212, 0, 3) == true);
    assert(test(371, 0) == false && !test(212, 0, 9));
    put(m, 0x788030 + 336, 5);
    assert(s.supplies(f.step(), supplies) && test(212, 0, 1) == true);
    m[0x799dfc] = 1;
    put(m, 0x788030 + 2 * 348 + 336, 0);
    assert(s.supplies(f.step(), supplies));
    assert(test(419, 1) == true && test(379, 1, 67) == false && test(379, 1, 67, 1) == true);
    assert(test(192, 3) == true && test(287, 0xc043, 1) == true && test(249, 0xc043, 1) == true);
    assert(test(289, 0) == true && test(212, 0xc042, 0) == true && test(212, 0xc042, 4) == false);
    m[0x79add8] = 1;
    assert(s.supplies(f.step(), supplies) && test(192, 3) == false);
    assert(test(372, 3) == true);
    put(m, 0x799df4, 2);
    assert(s.supplies(f.step(), supplies) && test(289, 0) == false && test(288, 0) == true);
    half(m, 0x79ae08, 233);
    half(m, 0x79ae08 + 520, 1);
    assert(!s.supplies(f.step(), supplies) && supplies.party.empty());
    half(m, 0x79ae08, 15);
    assert(s.supplies(f.step(), supplies) && !s.supplies(t, supplies) && !supplies.stamp.generation);
}

constexpr unsigned bankSizes[] = {10240, 128, 128, 256, 256, 256, 512, 64};
void initStory(Bytes &m) {
    for (unsigned i = 0; i < 8; ++i)
        half(m, 0x6e3e00 + 2 * i, bankSizes[i]);
    for (unsigned i = 0; i < 68; ++i) {
        auto p = 0x6e4000 + 4 * i;
        put(m, 0x6e4d70 + 4 * i, p);
        text(m, p, i == 1 ? "sn" : std::to_string(10 + i));
    }
}

void travelTest(Open edition) {
    Fixture f(edition);
    auto &m = f.m;
    auto &s = f.session;
    initStory(m);
    for (unsigned i = 0; i < 20; ++i) {
        m[0x6b18e0 + i] = 19 - i;
        put(m, 0x6b1890 + i * 4, 0x6d1000 + i * 32);
        text(m, 0x6d1000 + i * 32, "Town" + std::to_string(i));
    }
    for (unsigned i = 0; i < 66; ++i) {
        unsigned p = 0x6e4970 + i * 8, q = 0x6e7530 + i * 6;
        m[p] = m[q] = i < 56 ? 1 + i : i < 61 ? 15 + i : 20 + i;
        m[q + 1] = 255;
        half(m, q + 2, 70 + i);
        half(m, q + 4, 112);
        put(m, p + 4, 0x6e4400 + i * 16);
        text(m, 0x6e4400 + i * 16, "room" + std::to_string(i));
    }
    constexpr unsigned root = 0x84ca80;
    m[root + 54 / 8] = 1 << (54 % 8);
    m[root + 10070 / 8] = 1 << (10070 % 8);
    m[root + 3344 + 32 + 3] = 4;
    Travel tr;
    auto t = f.step();
    assert(s.travel(t, tr));
    assert(!tr.leader && !tr.returnPoint());
    Instruction cmd{};
    cmd.opcode = 120;
    cmd.format = "sfffbb";
    cmd.literal = "ROOM";
    cmd.operands = {0, 0x43900f5c, 0xc48a928f, 0, 1, 7};
    auto e = TravelEvent::read(cmd);
    assert(e && e->map == "room" && e->mode == 1 && e->service == 7);
    assert(std::bit_cast<unsigned>(e->position->at(0)) == 0x43900f00);
    assert(std::bit_cast<unsigned>(e->position->at(1)) == 0xc48a92c0);
    cmd.operands[1] = 0x7f800000;
    assert(!TravelEvent::read(cmd));
    cmd.literal = "../room";
    assert(!TravelEvent::key(cmd.literal));
    constexpr unsigned player = 0x850000;
    put(m, 0x7b50a0, player);
    m[player + 40] = 1;
    m[player + 41] = 2;
    m[player + 42] = 1;
    put(m, player + 56, std::bit_cast<unsigned>(7.f));
    m[player + 236] = 1;
    put(m, player + 252, 0x3f800000);
    text(m, 0x9c30e0, "town");
    text(m, 0x9c3410, "inn");
    m[0x7057cc] = 1;
    assert(s.travel(f.step(), tr) && tr.returnPoint() && tr.returnPoint()->map == "inn");
    assert(tr.leader && tr.leader->pending && tr.leader->next() && tr.leader->next()->at(0) == 7);
    auto plan = *tr.leader;
    Instruction mark{};
    mark.opcode = 121;
    mark.operands[0] = 2;
    assert(TravelEvent::stop(TravelEvent::read(mark)->mode) == Destination::reinhart);
    assert(!TravelEvent::stop(71));
    mark.opcode = 139;
    assert(TravelEvent::read(mark)->phase() == Clock::Phase::dusk);
    mark.opcode = 241;
    mark.format = "bfff";
    mark.operands = {1, 0, std::bit_cast<unsigned>(12.f), 0};
    m[0x8e5600] = 3;
    half(m, 0x72e5f0 + 144, 70);
    put(m, 0x7ae370 + 27456 + 16, std::bit_cast<unsigned>(18.f));
    assert(s.travel(f.step(), tr) && tr.trail && tr.remembered == Destination::telpador);
    auto &trail = *tr.trail;
    assert(trail.target(2) && (*trail.target(2))[0] == 18 && !trail.target(0) && !trail.target(3));
    assert(trail.seed(*TravelEvent::read(mark)) && trail.history[1][1] == 12);
    mark.operands[0] = 64;
    assert(!TravelEvent::read(mark));
    put(m, 0x7ae370 + 26432, UINT32_MAX);
    assert(s.travel(f.step(), tr) && !tr.trail && tr.leader);
    put(m, 0x7ae370 + 26432, 0);
    using K = TravelEvent::Kind;
    assert(plan.plan({K::clearPath}) && !plan.next());
    for (int j = 0; j < 17; j++)
        assert(plan.plan({K::waypoint, {}, Itinerary::Point{float(j), 3, 4}}));
    assert(plan.count == 16 && plan.path[15][0] == 16 && plan.path[14][0] == 14);
    plan.world = true;
    assert(plan.plan({K::waypoint, {}, Itinerary::Point{2, 3, 4}}));
    assert(plan.path[15][2] == 5 && plan.path[15][1] > 0.92f && plan.path[15][1] < 0.93f);
    m[0x9c3410] = 0;
    assert(s.travel(f.step(), tr) && !tr.returnPoint() && tr.regular);
    m[0x7057cc] = 0;
    m[player + 41] = 17;
    assert(s.travel(f.step(), tr) && !tr.leader && tr.returnPoint() && tr.returnPoint()->map == "town" &&
           !tr.once);
    assert(tr.menu.front().name == "Town19" && !tr.menu.front().unlocked);
    assert(tr.stop(Destination::portSelmi) == &tr.menu[16] && tr.menu[16].unlocked);
    auto &pin = tr.pins[56];
    assert(pin.realm() == Realm::fairy && pin.icon == -1 && pin.x == 126 && pin.y == 112);
    assert(pin.matches("fieldroom56a") && !pin.matches("room55") && pin.discovered);
    assert(!tr.pins[55].discovered && tr.pins.back().realm() == Realm::dark);
    assert(tr.revealed(Realm::fairy, 10, 1) == true && tr.revealed(Realm::surface, 10, 1) == false);
    assert(!tr.revealed(Realm::dark, 16, 1) && !tr.revealed(Realm::fairy, 0, 16));
    m[0x6b18e0] = 0;
    assert(!s.travel(f.step(), tr) && !tr.stop(Destination::portSelmi));
    m[0x6b18e0] = 19;
    assert(s.travel(f.step(), tr) && !s.travel(t, tr) && !tr.stamp.generation);
    put(m, 0x6e4974, UINT32_MAX);
    assert(!s.travel(f.step(), tr) && tr.menu[0].name.empty());
}

void storyTest(Fixture &f) {
    auto &m = f.m;
    auto &s = f.session;
    Story a, b;
    unsigned last = 0;
    for (auto &e : milestones) {
        unsigned bit = unsigned(e.gate);
        assert(bit > last && bit < 10240);
        last = bit;
        assert(!e.name.empty() && milestone(e.name) == e.gate && milestoneName(bit) == e.name);
    }
    assert(!milestone("") && !milestone("unknown") && milestoneName(65537).empty());
    static_assert(milestone("towerOpened") == Milestone::towerOpened);
    constexpr unsigned root = 0x84ca80;
    initStory(m);
    auto t = f.step();
    assert(s.story(t, a) && a.era() == Era::childhood && a.route() == Route::undecided);
    assert(!a.test({0, "xx"}) && !a.test({128, "sn"}));
    for (unsigned i = 0; i < 8; ++i) {
        assert(a.bit(i, bankSizes[i] - 1, 127) == false);
        assert(!a.bit(i, bankSizes[i], 0));
    }
    assert(!a.bit(8, 0, 0) && !a.bit(1, 0, 128));
    m[root + 1280 + 16 + 1] = 4;
    m[root + 3511] = 128;
    m[root] = 0x22;
    assert(s.story(f.step(), b) && b.route() == Route::bianca && b.era() == Era::adulthood);
    assert(b.bit(7, 63, 0) == true && b.test({10, "sa"}) == true && b.test({10, "sn"}) == true);
    assert(b.entered(a, Flag::gate(Milestone::adulthood)) == true);
    {
        unsigned global = 0, local = 0, other = 0;
        assert(b.changes(a, [&](Story::Change c) {
            assert(c.set && b.bit(c.bank, c.bit, c.slot) == true);
            if (c.global())
                ++global;
            else if (c.bank == 1) {
                assert(c.slot == 1 && c.bit == 10);
                ++local;
            } else {
                assert(c.bank == 7 && c.bit == 63);
                ++other;
            }
        }));
        assert(global == 2 && local == 1 && other == 1);
        Story all = b;
        for (auto &byte : all.banks)
            byte ^= 255;
        all.stamp.tick++;
        unsigned total = 0;
        assert(all.changes(b, [&](Story::Change c) {
            assert(b.bit(c.bank, c.bit, c.slot) == !c.set && all.bit(c.bank, c.bit, c.slot) == c.set);
            ++total;
        }));
        assert(total == 8 * all.banks.size());
        all.stamp.generation++;
        assert(!all.changes(b, [](auto) { assert(false); }));
        all.stamp.generation--;
        all.regions[0][0] = '?';
        assert(!all.changes(b, [](auto) { assert(false); }));
        assert(!b.changes(b, [](auto) { assert(false); }));
        Instruction i{};
        i.opcode = 132;
        i.operands = {3, 0, 616, 17, 0, 637};
        auto refs = FlagLinks::read(i);
        assert(refs.references(0, 616) && refs.references(0, 637) && !refs.references(1, 637) && !i.flag());
        i.opcode = 283;
        i.operands[0] = 29;
        refs = FlagLinks::read(i);
        assert(refs.entries().size() == 3 && refs.references(0, 920));
        i.opcode = 318;
        i.operands[0] = 5;
        refs = FlagLinks::read(i);
        assert(refs.entries().size() == 2 && refs.references(0, 9505));
        TrackState tracks{};
        assert(!FlagLinks::read(i, &tracks).references(0, 9505));
        tracks.tracks[5] = 6;
        assert(FlagLinks::read(i, &tracks).references(0, 9506));
        static_assert(Travel::Pin::fromFlag(10084) == 85 && !Travel::Pin::fromFlag(10075));
        static_assert(milestone("zoomAbbey") == Milestone::zoomAbbey);
    }

    assert(!a.entered(b, {10, "sn"}));
    std::array conditions = {Flag::gate(Milestone::adulthood), Flag::gate(Milestone::cleared, false),
                             Flag{10, "sn"}};
    assert(b.all(conditions) == true && a.all(conditions) == false);
    conditions[2].region = "??";
    assert(!b.all(conditions));
    m[root] = 0xe6;
    assert(s.story(f.step(), a) && !a.route() && a.era() == Era::secondGeneration);
    assert(a.test(Milestone::cleared) == true && a.entered(b, {10, "sn"}) == false);
    assert(!s.story(t, b) && !b.stamp.generation && !b.test({10, "sn"}));
    m[root] = 0;
    m[root + 79] = 1;
    assert(s.story(f.step(), b) && !b.route());
    m[root + 79] = 3;
    assert(s.story(f.step(), b) && b.route() == Route::bianca && b.test(Milestone::spouseJoined) == false);
    m[root + 79] = 5;
    assert(s.story(f.step(), b) && b.route() == Route::flora && b.spouse() == Route::undecided &&
           b.test(Milestone::floraRoute) == false);
    constexpr unsigned bride = 0x788030 + 5 * 348;
    half(m, bride + 54, 5);
    half(m, bride + 56, 5);
    std::memcpy(m.data() + bride + 58, "\x83\x66\x83\x7b\x83\x89", 7);
    assert(s.story(f.step(), b) && b.route() == Route::debora && b.spouse() == Route::undecided);
    m[bride + 58] = 0;
    m[root] = 2;
    assert(s.story(f.step(), b) && !b.route());
    m[root + 79] = 0;
    m[root] = 4;
    s.reset();
    assert(s.story(f.step(), b) && b.route() == Route::flora && b.spouse() == Route::flora &&
           !b.entered(a, {1, "gl", false}));
    put(m, 0x6e4d70, UINT32_MAX);
    assert(!s.story(f.step(), a) && !a.stamp.generation);
}

void scenarioTest() {
    std::array<Bytes, 4> files;
    std::array<std::span<const uint8_t>, 4> spans;
    for (unsigned i = 0; i < 4; ++i) {
        auto &m = files[i];
        const unsigned n = i == 3 ? 39 : 100;
        unsigned p = (16 + n * 8 + 15) & ~15u;
        m.resize(p + n * 192);
        put(m, 0, n);
        for (unsigned j = 0; j < n; ++j, p += 192) {
            put(m, 16 + 8 * j, p);
            put(m, 20 + 8 * j, 192);
            text(m, p, "TITLSample");
            text(m, p + 32, "AGE ");
            half(m, p + 36, 3);
            text(m, p + 128, "CHAR");
            text(m, p + 144, "FLAGgl");
            half(m, p + 150, 5);
            for (unsigned k = 0; k < 5; ++k)
                half(m, p + 152 + 2 * k, k + 7);
            text(m, p + 176, "NULL");
        }
        spans[i] = m;
    }
    Scenarios book;
    assert(book.load(spans) && book.entries().size() == 339);
    const auto &x = book.entries().back();
    assert(x.id == 338 && x.chapter == 3 && x.title == "Sample" && x.mentions({11}) && !x.mentions({12}));
    Bytes labels(511 * 48);
    for (unsigned i = 0; i < 339; ++i) {
        const auto p = i * 48;
        half(labels, p, i < 335 ? 3 : 0xffff);
        half(labels, p + 2, i / 100);
        half(labels, p + 4, i % 100);
        if (i < 335)
            text(labels, p + 6, "Example");
    }
    std::memset(labels.data() + 6, 120, 42);
    assert(book.load(spans, labels) && book.entries()[0].label.size() == 42 &&
           book.entries()[320].label == "Example" && book.entries().back().label.empty());
    half(labels, 4, 123);
    assert(!book.load(spans, labels) && book.entries().empty());
    const auto original = spans[3];
    spans[3] = original.first(original.size() - 1);
    assert(!book.load(spans) && book.entries().empty());
    spans[3] = original;
    half(files[3], unsigned(files[3].size()) - 42, 0xffff);
    assert(!book.load(spans));
    put(files[0], 16, 0xfffffff0);
    assert(!book.load(spans));
}

void fieldTest(Fixture &f) {
    auto &s = f.session;
    auto &m = f.m;
    constexpr unsigned field = 0x7b7b00, person = 0x788030 + 2 * 348;
    auto actor = [&](unsigned i, unsigned model, unsigned formation) {
        unsigned p = field + 992 * i, link = 0xb00000 + 64 * i;
        put(m, p + 12, 0x3f800000);
        put(m, p + 284, formation);
        put(m, p + 288, model);
        put(m, p + 296, i);
        put(m, p - 640, link);
        put(m, link + 12, link);
        put(m, link + 16, 0x72b880);
    };
    put(m, 0x7fb7b8, 6);
    actor(0, 8, 0);
    actor(1, 62, 1);
    actor(2, 61, 2);
    actor(3, 8, 11);
    actor(4, 8, 3);
    actor(5, 8, 11);
    half(m, 0x7fbd98, 1);
    half(m, 0x7fbd9a, 2);
    half(m, 0x7fbd9c, 4);
    put(m, 0x799df0, 2);
    put(m, 0x799df4, 2);
    put(m, 0x799db0, 0x788030);
    put(m, 0x799db4, person);
    half(m, person + 54, 2);
    half(m, person + 56, 2);
    text(m, person + 58, "Jo");
    constexpr unsigned npc = field + 3 * 992;
    put(m, npc + 324, 0x4000);
    put(m, npc + 332, 8);
    Field a, b;
    auto t = f.step();
    assert(s.field(t, a) && a.member(2) == a.actor(4) && a.find(Character::hero) == a.actor(0));
    assert(a.actor(1)->role == Role::transport && !a.actor(2)->member && !a.actor(6));
    assert(a.contact() == a.actor(3) && a.contact()->interaction == Interaction::engaging);
    put(m, npc + 332, 9);
    put(m, field, 0x3f800000);
    put(m, field + 292, 1);
    assert(s.field(f.step(), b) && b.contact()->interaction == Interaction::engaged);
    auto moved = movement(a, b, 0);
    assert(moved && moved->delta[0] == 1 && moved->animationChanged);
    put(m, 0x799db0, person);
    put(m, 0x799db4, 0x788030);
    assert(s.field(f.step(), a) && a.find(Character::bianca) == a.actor(0) && !movement(b, a, 0));
    put(m, 0x799db4, person);
    assert(s.field(f.step(), b) && !b.find(Character::bianca));
    put(m, 0x799db4, 0x788030);
    put(m, 0x82d5f0, 0x72cf80);
    put(m, 0xb00010, 0x72cf80);
    assert(s.field(f.step(), a) && a.actor(0)->attached && !a.contact());
    put(m, 0x82d5f0, 0x72b880);
    put(m, 0xb00010, 0x72b880);
    assert(!s.field(t, b) && b.actors().empty());
}

void extensionTest(Fixture &f) {
    auto &m = f.m;
    auto &s = f.session;
    put(m, 0x6e4d70, 0x6e4000);
    put(m, 0x7b7804, 3);
    text(m, 0x8271cc, "hill");
    party::Party team;
    team.install(example::packs());
    assert(team.join("guild.scout"));
    constexpr std::array flags{Flag::gate(Milestone::cleared, false)};
    const std::array rules{
        party::Condition{"route.open", flags, Character::bianca, Era::childhood, Route::flora}};
    auto t = f.step();
    assert(party::beginAt(team, s, t, rules));
    assert(team.reading()->id == "route.trail" && team.reading()->rtl() == (s.language() == "ar"));
    team.cancel();
    m[0x84ca80] = 0x84;
    f.step();
    assert(!party::beginAt(team, s, t, rules));
    assert(party::beginAt(team, s, s.view().stamp, rules) && team.reading()->id == "route.watch");
    team.cancel();
    text(m, 0x8271cc, "elsewhere");
    assert(!party::beginAt(team, s, f.step(), rules));
    text(m, 0x8271cc, "hill");
    half(m, 0x7451f8, 1);
    assert(!party::beginAt(team, s, f.step(), rules));
    half(m, 0x7451f8, 0);
}

void creditTest() {
    Voices v("en");
    Page source{Source::scenario, 533065, 0};
    auto tagged = "@\x8f\x97@@\x96\xba@hello";
    auto named = SpeakerHeader::read(tagged, "zh", "xdb1", source);
    assert(named.inferred && named.token == SpeakerHeader::Token::daughter);
    assert(!SpeakerHeader::read(tagged, "zh", "other", source).inferred);
    assert(!SpeakerHeader::read(tagged, "ja", "xdb1", source).inferred);
    source.page = 1;
    assert(!SpeakerHeader::read(tagged, "zh", "xdb1", source).inferred);
    assert(SpeakerHeader::read("@\x8f\x97@hello", "ja", "cdf3b", {Source::scenario, 1060008, 0}).notice);
    const char *a = "@\x92\x6a@Jo: Welcome";
    auto h = SpeakerHeader::parse(a, "en");
    assert(v.lookup(h).empty());
    v.learn("snf1b", 18, a);
    assert(v.lookup(h).empty());
    v.learn("snf1b", 19, a);
    assert(v.lookup(h) == "captain");
    v.learn("ma1f1", 213, a);
    v.learn("snf1b", 19, a);
    assert(v.lookup(h).empty());
    assert(v.lookup(SpeakerHeader::parse("@\x92\x6a@@\x8e\x71@ Hi @\x96\xba@: Hi", "en")) == "twins");
    assert(SpeakerHeader::parse("@\x92\x6a@... \x81\x96@FS17@", "ar").anonymous);
    assert(!SpeakerHeader::parse("Plain text", "en").anonymous);

    Bytes group(144);
    put(group, 0, 2);
    put(group, 16, 32);
    put(group, 20, 48);
    put(group, 24, 96);
    put(group, 28, 16);
    text(group, 32, "MSDA");
    put(group, 36, 0x10000);
    put(group, 40, 1);
    put(group, 48, 7);
    put(group, 52, 2);
    text(group, 96, "NEXT");
    auto visit = [&](unsigned start, bool tail) {
        put(group, 56, start - 32);
        std::vector<std::string> lines;
        try {
            local::messages(group, tail, [&](unsigned id, unsigned n, std::string_view p) {
                assert(id == 7 && n == lines.size());
                lines.emplace_back(p);
            });
            return lines.size() == 2 && lines[0] == "one" && lines[1] == "two";
        } catch (const std::runtime_error &) {
            return false;
        }
    };
    for (auto off : {64u, 80u, 112u}) {
        text(group, off, "one");
        text(group, off + 4, "two");
        assert(visit(off, true));
        assert(visit(off, false) == (off == 64));
    }
    assert(!visit(48, true) && !visit(96, true) && !visit(140, true));
    text(group, 92, "one");
    assert(!visit(92, true));
    put(group, 28, UINT32_MAX);
    assert(!visit(64, true));
}

void lineTest(Fixture &f) {
    auto &s = f.session;
    auto &m = f.m;
    constexpr unsigned dir = 0xc00000, body = dir + 28, other = 0x7b7b00 + 5 * 992;
    half(m, 0x7454b2, 2);
    text(m, 0x745a7c, "hello");
    put(m, 0x9a14e4, dir);
    text(m, dir, "MSDA");
    put(m, dir + 4, 0x10000);
    put(m, dir + 8, 1);
    put(m, dir + 12, dir + 16);
    put(m, dir + 16, 72);
    put(m, dir + 20, 0x102);
    put(m, dir + 24, body);
    const char *speakerDelimiter = (s.language() == "en" || s.language() == "es" || s.language() == "it") ? ": " : "\x81\x75";
    std::string first = std::string("@\x92\x6a@Jo") + speakerDelimiter + "hello";
    std::string second = "@\x92\x6a@\x81\x96hi";
    const unsigned next = body + unsigned(first.size()) + 1;
    text(m, body, first);
    text(m, next, second);
    put(m, 0x745a64, next);
    Line line;
    auto t = f.step();
    assert(s.line(t, line) && line.key.source == Source::scenario && line.key.message == 72);
    assert(line.pages == 2 && line.key.page == 0 && line.script == first && line.voiceTag.size() == 2);
    assert(line.speaker.basis == Attribution::memberName && line.speaker.member->record == 2);
    assert(line.speaker.actor == 0 && line.contact == 3);
    Speakers rules;
    assert(rules.character(s, line) == 2);
    assert(rules.bind(s.disc(), "hill", line.key, 4) && !rules.bind(s.disc(), "hill", line.key, 6));
    assert(rules.character(s, line) == 4);
    put(m, 0x745a64, next + unsigned(second.size()));
    t = f.step();
    assert(!rules.character(s, line));
    assert(s.line(t, line) && line.key.page == 1 && line.anonymous &&
           line.speaker.basis == Attribution::contact);
    assert(line.contact == 3 && line.speaker.actor == 3 && !rules.character(s, line));
    put(m, other + 324, 0x4000);
    put(m, other + 332, 9);
    assert(s.line(f.step(), line) && !line.contact && !line.speaker.actor);
    // The last resident can own the interaction even without a successor.
    constexpr unsigned earlier = 0x7b7b00 + 3 * 992;
    put(m, earlier + 324, 0);
    assert(s.line(f.step(), line) && line.contact == 5 && line.speaker.actor == 5);
    put(m, earlier + 324, 0x4000);
    put(m, other - 640, UINT32_MAX);
    text(m, next, "narration");
    put(m, 0x745a64, next + 9);
    assert(s.line(f.step(), line) && line.contact == 3 && line.speaker.basis == Attribution::unknown);
    put(m, 0x745a64, next);
    text(m, 0x788030 + 58, "Jo");
    assert(s.line(f.step(), line) && line.speaker.basis == Attribution::label && !line.speaker.member);
    // A local template can disambiguate a name left in another
    // language by an imported log. Conflicting names remain unresolved.
    constexpr unsigned cp = 0x1000000, local = cp + 32 + 2 * 160;
    text(m, cp, "CPRA");
    put(m, cp + 4, 32);
    put(m, cp + 8, Rules::peopleBytes);
    put(m, 0x7047b4, cp);
    put(m, 0x7047b8, cp + 32);
    put(m, 0x7047bc, cp + Rules::peopleBytes);
    half(m, local, 2);
    text(m, local + 4, "Jo");
    text(m, 0x788030 + 2 * 348 + 58, "Other");
    assert(s.line(f.step(), line) && !line.speaker.member);
    text(m, 0x788030 + 58, "Pat");
    assert(s.line(f.step(), line) && line.speaker.basis == Attribution::templateName &&
           line.speaker.label == "Jo" && line.speaker.member->name == "Other" && line.speaker.actor == 0);
    put(m, 0x7047b4, UINT32_MAX);
    assert(s.line(f.step(), line) && !line.speaker.member);
    put(m, 0x7047b4, cp);
    const unsigned child = 0x788030 + 6 * 348;
    half(m, child + 54, 6);
    half(m, child + 56, 6);
    text(m, child + 58, "Jan");
    std::string token = std::string("@\x92\x6a@@\x8e\x71@") + speakerDelimiter + "hello";
    if (s.language() == "ar") {
        std::string folded = "@\x8f\x97@hello\x81\x46\xe4\x4d\xe4\x6d";
        text(m, local + 4, "\xe4\xd3");
        text(m, next, folded);
        put(m, 0x745a64, next + unsigned(folded.size()));
        assert(s.line(f.step(), line) && line.speaker.basis == Attribution::templateName);
        text(m, local + 4, "\xe4\xd3\xe4");
        assert(s.line(f.step(), line) && !line.speaker.member);
        token = "@\x92\x6a@hello\x81\x46@\x8e\x71@";
        std::string star = "@\x92\x6a@hello\x81\x96\nmore";
        text(m, next, star);
        put(m, 0x745a64, next + unsigned(star.size()));
        assert(s.line(f.step(), line) && line.anonymous && line.contact == 3 && line.speaker.actor == 3);
    }
    text(m, next, token);
    put(m, 0x745a64, next + unsigned(token.size()));
    assert(s.line(f.step(), line) && line.speaker.basis == Attribution::placeholder &&
           line.speaker.member->is(Character::son) && line.speaker.label == "Jan");
    auto tagged = [&](std::string code) {
        std::string row = "@\x92\x6a@" + code + speakerDelimiter + "hello";
        text(m, next, row);
        put(m, 0x745a64, next + unsigned(row.size()));
        assert(s.line(f.step(), line));
        return line.speaker;
    };
    assert(tagged("@\x8e\xe5@").member->is(Character::hero));
    auto saveFlags = m[0x84ca80];
    m[0x84ca80] = 2;
    assert(tagged("@\x8d\xc8@").member->is(Character::bianca));
    m[0x84ca80] = 6;
    assert(!tagged("@\x8d\xc8@").member);
    m[0x84ca80] = saveFlags;
    constexpr unsigned cub = 0x788030 + 348 * 10;
    half(m, cub + 56, 10);
    text(m, cub + 58, "Cub");
    for (unsigned id : {16u, 17u, 18u}) {
        half(m, cub + 54, id);
        auto voice = tagged("@\x95\x5e@");
        if (id == 18)
            assert(!voice.member);
        else
            assert(voice.member && voice.member->record == 10 && voice.label == "Cub");
    }
    assert(tagged("\x8d@").label == "\x8d@");
    assert(tagged("@FS17@\x81\x96").label.empty() && line.anonymous);
    assert(tagged("@no@").label.empty());
    // Localized text may be reordered or shared by several IDs.
    put(m, dir + 8, 3);
    for (unsigned i = 0; i < 3; ++i) {
        put(m, dir + 16 + 12 * i, 40 + i);
        put(m, dir + 20 + 12 * i, 1);
        put(m, dir + 24 + 12 * i, dir + 100 + (2 - i) * 10);
        text(m, dir + 100 + i * 10, "test");
    }
    put(m, 0x745a64, dir + 104);
    assert(s.line(f.step(), line) && line.key.message == 42);
    put(m, dir + 24, dir + 102);
    assert(!s.line(f.step(), line) && line.script.empty());
    put(m, dir + 24, dir + 100);
    assert(!s.line(f.step(), line) && line.script.empty());
    put(m, dir + 8, UINT32_MAX);
    assert(!s.line(f.step(), line) && line.script.empty() && !line.contact);
    put(m, dir + 8, 1);
    put(m, dir + 24, 0x1ffffff);
    put(m, 0x745a64, 0x1ffffff);
    assert(!s.line(f.step(), line));
    put(m, 0x9a14e4, 0);
    put(m, 0x82d5f0, 0x747780);
    constexpr unsigned table = 0x762fc0, base = table + 1024;
    put(m, 0x748370, table);
    for (unsigned i = 0; i < 512; ++i)
        half(m, table + i * 2, 16 * i);
    text(m, base + 16, "one");
    text(m, base + 20, "two");
    put(m, 0x745a64, base + 23);
    assert(s.line(f.step(), line) && line.key.source == Source::battle && line.key.message == 1 &&
           line.key.page == 1);
    assert(!line.speaker.actor && !line.contact);
    put(m, 0x743d98, 0x743da0);
    text(m, 0x743db8, "one");
    put(m, 0x745a64, 0x743dbb);
    assert(s.line(f.step(), line) && line.key.source == Source::generated &&
           !rules.bind(s.disc(), "hill", line.key, 1));
    s.reset();
    assert(!s.line(line.stamp, line) && !line.stamp.generation);
}

void bestiaryTest(Open edition) {
    Fixture f(edition);
    auto &m = f.m;
    constexpr unsigned cp = 0x1000000, en = 0x1010000, table = cp + Bestiary::monsterStart;
    put(m, 0x7047b4, cp);
    put(m, 0x7047c4, table);
    put(m, 0x70478c, en);
    put(m, 0x704790, en + 32);
    put(m, 0x704798, en + Bestiary::areaBytes);
    text(m, cp, "CPRA");
    put(m, cp + 16, Bestiary::monsterStart);
    text(m, en, "ENPR");
    put(m, en + 4, 32);
    put(m, en + 8, Bestiary::areaBytes);
    for (unsigned i = 0; i < Bestiary::monsterCount; ++i)
        half(m, table + 72 * i, i);
    for (unsigned i = 0; i < Bestiary::areaCount; ++i)
        half(m, en + 32 + 82 * i, i);
    text(m, table + 2, "Example");
    half(m, table + 30, 35);
    half(m, table + 34, 45);
    half(m, table + 38, 4);
    half(m, table + 68, 3);
    half(m, table + 70, 24);
    half(m, en + 32 + 8, 1);
    half(m, en + 32 + 16, 5);
    half(m, 0x6db270 + 6, 9);
    Bestiary book;
    auto t = f.step();
    assert(f.session.bestiary(t, book));
    {
        using R = WalkCheck::Result;
        Instruction gate{};
        gate.opcode = 91;
        assert(!EncounterSwitch::read(gate)->enabled);
        initStory(m);
        WildAtlas atlas;
        assert(!f.session.wild(t, atlas));
        constexpr unsigned rates = en + 0x1c44, table = rates + 80, root = 0x7474d0;
        put(m, 0x704794, rates);
        put(m, 0x70479c, table);
        for (unsigned row : {0, 26, 110}) {
            text(m, table + row * 14, "hall");
            half(m, table + row * 14 + 10, 5);
            text(m, table + (row + 1) * 14, "0");
        }
        for (unsigned j = 0; j < 21; ++j)
            text(m, 0x6b5130 + 8 * j, "abcd");
        put(m, 0x6b4c10, std::bit_cast<unsigned>(1.f));
        half(m, rates + 36, 6);
        half(m, rates + 38, 2);
        put(m, 0x7042e8, 1);
        text(m, 0x8271cc, "hall");
        put(m, root + 484, UINT32_MAX);
        put(m, root + 432, 5);
        m[root] = 1;
        put(m, root + 440, 8);
        m[0x6b4c30 + 16] = 15;
        assert(f.session.wild(t, atlas) && atlas.current && atlas.current->pool == 5);
        assert(atlas.next(0).result == R::disabled);
        auto &w = atlas.state;
        w.scriptEnabled = true;
        auto check = atlas.next(1);
        assert(check.result == R::roll && check.test->steps == 9 && check.test->grace == 7);
        assert(check.test->draws() == 2 && check.test->range == 252 && check.test->check(1, 3) &&
               !check.test->check(1, 4));
        w.steps = 59;
        auto late = atlas.next(2);
        assert(late.test->range == 6 && late.test->draws() == 1 && late.test->check(2, 5));
        w.lastPool = 6;
        assert(atlas.next(0).result == R::grace);
        w.repel = 2;
        w.level = 5;
        assert(atlas.next(1).result == R::repel);
        w.repel = 1;
        assert(atlas.next(1).result == R::expired);
        auto z = atlas.world(Era::childhood, 0, "abcda1d");
        assert(z && z->pool == 15 && z->cell == 16 && !atlas.world(Era::childhood, 0, "abcda0d"));
        assert(atlas.world(Era::adulthood, 0, "abcder0")->pool == 81);
        assert(!atlas.room(Era::childhood, "unknown"));
        put(m, 0x70479c, UINT32_MAX);
        assert(!f.session.wild(t, atlas) && !atlas.current && !atlas.stamp.generation);
    }
    auto *enemy = book.monster(0);
    assert(enemy && enemy->hp == 35 && enemy->experience == 45 && enemy->name == "Example");
    assert(enemy->dropDenominator() == 1 && enemy->dropDenominator(true) == 8);
    assert(!book.monster(Bestiary::monsterCount) && !book.monster(1)->dropDenominator());
    assert(book.region(0)->permitsRecruitment && book.region(0)->choices[0].weight == 5);
    assert(book.recruitDenominator(0, 0) == 9 && !book.recruitDenominator(0, 1) &&
           !book.recruitDenominator(0, 3));
    Recruitment roster;
    initStory(m);
    put(m, 0x788178, 10);
    put(m, 0x788174, 9);
    half(m, en + 34, 17);
    assert(f.session.bestiary(f.step(), book));
    auto gate = [&](JoinGate expected, bool scripted = false) {
        assert(f.session.recruitment(f.step(), roster));
        auto offer = book.check(roster, 0, 0, scripted);
        assert(offer.character == 24 && offer.gate == expected);
        return offer;
    };
    assert(book.check({}, 0, 0).gate == JoinGate::unavailable);
    gate(JoinGate::wagon);
    m[0x799dfc] = m[0x79add8] = 1;
    gate(JoinGate::level);
    assert(roster.level == 9 && book.check(roster, 0, 1).gate == JoinGate::area);
    assert(gate(JoinGate::guaranteed, true).denominator == 1);
    put(m, 0x788174, 99);
    gate(JoinGate::keeper);
    m[0x84ca89] = 128;
    gate(JoinGate::purchase);
    m[0x84ca8a] = 1;
    assert(gate(JoinGate::roll).denominator == 9);
    assert(book.check(roster, 1, 0).gate == JoinGate::species);
    for (unsigned j = 0; j < 200; ++j) {
        auto p = 0x788030 + (209 - j) * 348;
        m[p] = 1;
        half(m, p + 54, j < 3 ? 24 : 10);
        if (j == 0)
            assert(gate(JoinGate::rate).owned == 1);
        if (j == 2)
            gate(JoinGate::limit, true);
    }
    gate(JoinGate::capacity);
    assert(roster.owned[2] == 197);
    half(m, 0x788030 + 10 * 348 + 54, 99);
    assert(!f.session.recruitment(f.step(), roster) && !roster.stamp.generation);
    assert(!f.session.recruitment(t, roster));
    half(m, table + 40, 7);
    assert(f.session.bestiary(f.step(), book) && book.monster(0)->dropDenominator() == 4096);
    assert(!f.session.bestiary(t, book) && !book.region(0));
    half(m, en + 32 + 18, Bestiary::monsterCount);
    assert(!f.session.bestiary(f.step(), book) && !book.monster(0));
    put(m, 0x7047c4, UINT32_MAX);
    assert(!f.session.bestiary(f.step(), book));
}

Bytes battleTable() {
    Bytes b(44);
    std::copy(EventBattles::tag.begin(), EventBattles::tag.end(), b.begin());
    half(b, 16, 1);
    half(b, 18, 2);
    half(b, 20, 6);
    half(b, 22, 2);
    half(b, 28, 2);
    half(b, 30, 3);
    half(b, 32, 2);
    half(b, 34, 1);
    half(b, 36, 263);
    half(b, 42, 4);
    return b;
}
void battleTableTest() {
    EventBattles list;
    auto b = battleTable();
    assert(list.load(b) && list.entries().size() == 1);
    auto &r = *list.find(0);
    assert(r.groups().size() == 2 && r.count(2) == 4 && r.cues == 1 && !r.arena && r.parameter == 263);
    assert(!list.find(1) && !EventBattles::offset(b, UINT32_MAX));
    for (unsigned off : {0u, 16u, 18u, 20u, 22u, 28u, 30u, 42u}) {
        auto copy = b;
        half(copy, off, UINT16_MAX);
        assert(!list.load(copy) && list.entries().empty());
    }
    for (unsigned j = 0; j < b.size(); ++j)
        assert(!list.load(std::span(b).first(j)));
    assert(list.load(b));
}
void resistanceTest() {
    using A = Affinity;
    Use stronger{0, 0x2822};
    assert(stronger.empowered() && stronger.channel() == A::sleep && stronger.affinity() == 40);
    auto boosts = GearBonuses::unpack(0b01101, {7, -4, 20});
    assert(boosts.attack() == 7 && boosts.defense() == 0 && boosts.agility() == -4 && boosts.values[3] == 20);
    BattleDefense attacker{}, target{};
    attacker.character = 2;
    target.enemy = 7;
    assert(!attacker.estimate(target));
    attacker.physical = PhysicalStats{40, 20, 8};
    target.physical = PhysicalStats{1, 10, 7};
    assert(attacker.estimate(target) == 18);
    target.physical->guard = .5f;
    assert(attacker.estimate(target) == 9);
    assert(attacker.estimate(target, Strike{116, 2}) == 100);
    target.physical->guard = .25f;
    assert(attacker.estimate(target, Strike{85}) == 24);
    target.physical->untargetable = true;
    assert(attacker.estimate(target) == 0 && attacker.estimate(target, Strike{0, 1, false, false}) == 4);
    target.physical->untargetable = false;
    target.enemy = 45;
    assert(attacker.estimate(target) == 0 && attacker.estimate(target, Strike{0, 1, true}) == 4);
    target.character = 1;
    assert(attacker.estimate(target) == 4);
    attacker.weapon = 19;
    assert(attacker.estimate(target) == 0);
    attacker.weapon = 0;
    target.physical->defense = 160;
    assert(attacker.estimate(target) == -4 && !attacker.estimate(target, Strike{0, -1}));
    {
        BattleDefense actor{}, victim{};
        actor.character = 0;
        victim.enemy = 9;
        actor.physical = PhysicalStats{80, 8, 9};
        victim.physical = PhysicalStats{0, 40, 7};
        HitRules rules;
        constexpr std::array<uint32_t, 4> tape{4, 5, 0, 199999};
        assert(!rules.roll(actor, victim, {}, {}));
        auto crit = rules.roll(actor, victim, {0, 1, true}, tape);
        assert(crit && crit->amount == 80 && crit->consumed == 2 && crit->critical);
        assert(!rules.roll(actor, victim, {0, 1, true}, std::span(tape).first(1)));
        auto reserve = rules.reserve(80, victim, tape);
        assert(reserve && reserve->consumed == 2 && reserve->amount == 27);
        rules.spread = false;
        auto hit = rules.roll(actor, victim, {0, 1.5f}, {});
        assert(hit && hit->amount == 45 && !hit->consumed);
        victim.physical->guard = .5f;
        auto exact = rules.roll(actor, victim, {116}, {});
        assert(exact && exact->amount == 200);
        actor.physical->focused = true;
        auto focused = rules.roll(actor, victim, {}, tape);
        assert(focused && focused->spentFocus && focused->consumed == 1 && focused->amount == 30);
        victim.physical->untargetable = true;
        auto blocked = rules.roll(actor, victim, {}, {});
        assert(blocked && blocked->blocked && !blocked->consumed && !blocked->spentFocus);
        assert(actor.physical->focused);
    }
    {
        BattleDefense target{};
        HitRules rules{};
        target.character = 7;
        target.physical = PhysicalStats{};
        target.vitals = BattleVitals{70, 10, 100, 25, 50, 0, 50, false, {}};
        Skill spell{};
        spell.id = 1;
        spell.mp = 3;
        spell.use = {17, 17};
        spell.party = {15, 35};
        spell.monsters = {5, 10};
        constexpr std::array<uint32_t, 2> words{19, 0};
        auto heal = resolve(rules, spell, target, words);
        assert(heal && heal->amount == 30 && heal->consumed == 1);
        assert(!resolve(rules, spell, target, {}));
        target.enemy = 2;
        assert(resolve(rules, spell, target, words)->amount == 6);
        spell.id = 12;
        spell.use = {18, 0x121};
        assert(resolve(rules, spell, target, words)->amount == 34);
        target.enemy.reset();
        target.shield = 123;
        assert(resolve(rules, spell, target, words)->amount == 0);
        rules.blockPaidMagic = true;
        assert(resolve(rules, spell, target, {})->consumed == 0);
        rules.blockPaidMagic = false;
        spell.id = 85;
        assert(!resolve(rules, spell, target, words));
        spell.id = 44;
        spell.use = {65, 17};
        target.vitals->defenseModifier = 44;
        assert(resolve(rules, spell, target, {})->amount == 6);
        Article item{};
        item.id = 178;
        item.use = {25, 17};
        assert(!resolve(rules, item, target, words));
        target.vitals->permanent = BattleVitals::Attributes{};
        target.vitals->maxHP = 997;
        assert(resolve(rules, item, target, words)->amount == 2);
        item.id = 162;
        item.use = {17, 17};
        assert(resolve(rules, item, target, words)->amount == 38);
        target.vitals->hp = 0;
        assert(resolve(rules, item, target, {})->amount == 0);
        item.id = 39;
        item.use = {161, 17};
        assert(resolve(rules, item, target, words)->amount == 1);
    }
    BattleDefense d{};
    assert(!d.check(A::sleep, false));
    d.enemy = 12;
    assert(!d.check(A::none, true) && !d.check(Affinity(31), false));
    d.equipped.words = {1u << 14, 2u << 26};
    assert(d.check(A::sleep, false)->percent == 80 && d.check(A::poison, false)->percent == 33);
    assert(d.check(A::sleep, true)->percent == 100);
    assert(!d.check(A::poison, false)->passes(670) && d.check(A::poison, false)->passes(671));
    assert(d.check(A::poison, false)->passes(329) && !d.check(A::poison, false)->passes(330));
    d.weakened = true;
    assert(d.check(A::poison, false)->percent == 66);
    d.enemy.reset();
    d.character = 16;
    assert(d.check(A::poison, false)->percent == 37.5f);
    d.character = 31;
    assert(d.immune() && d.check(A::sleep, true)->percent == 0);
    d.character = 3;
    d.weakened = false;
    d.breathBarrier = true;
    d.equipped.equip(0x0140);
    assert(d.check(A::blaze, false, 64)->percent == 0x1.666664p+5f);
    d.equipped.equip(0x8080);
    d.equipped.equip(0x8040);
    assert(d.equipped.grade(A::seal) == 2 && d.equipped.grade(A::sleep) == 2);
    d.character = 0;
    d.equipped = {};
    d.head = 150;
    d.wardRings = 1;
    d.shield = 133;
    Skill sp{};
    sp.id = 36;
    sp.use = stronger;
    Article art{};
    art.use = stronger;
    assert(sp.check(d)->percent == 75.f / 16 && art.check(d)->percent == 75.f / 8);
}

void battleTest(Open edition) {
    Fixture f(edition);
    auto &s = f.session;
    auto &m = f.m;
    constexpr unsigned actors = 0x745fb0, turn = 0x79bd70, q = turn + 268;
    put(m, 0x82d5f0, 0x747780);
    put(m, 0x7483e8, actors);
    put(m, 0x7483ec, actors + 300);
    m[actors] = m[actors + 300] = m[actors + 6 * 300] = 1;
    put(m, actors + 132, 0x788030 + 348);
    put(m, actors + 300 + 132, 0x788030);
    put(m, actors + 6 * 300 + 144, 0x748580 + 480);
    m[0x748580 + 480] = 1;
    Encounter e;
    Round r;
    auto sample = [&](unsigned state) {
        put(m, turn, state);
        assert(s.encounter(f.step(), e));
        r.observe(e);
    };
    put(m, 0x747e0c, 0x72e6b0 + 12 * 0xb44);
    put(m, 0x747e08, 0x72e6b0 + 15 * 0xb44);
    put(m, 0x747e14, 0x72e6b0 + 13 * 0xb44);
    sample(10);
    assert(e.commandWindow == 12 && !e.opponent(6) && !e.event);
    auto catalog = battleTable();
    constexpr unsigned service = 0x9552d0, p = 0xa00000;
    std::copy(catalog.begin(), catalog.end(), m.begin() + p);
    put(m, service, p);
    put(m, service + 4, p + 16);
    put(m, service + 8, p + 16);
    put(m, service + 12, p + 18);
    put(m, service + 20, p + 20);
    put(m, service + 88, 5);
    sample(10);
    assert(e.event && e.event->id == 0 && e.event->round == 5);
    put(m, service + 96, 1);
    sample(10);
    assert(!e.event);
    put(m, service + 96, 0);
    put(m, service + 20, 0);
    sample(10);
    assert(!e.event);
    constexpr unsigned entry = actors + 6 * 300, table = 0xc00000;
    put(m, 0x7047c4, table);
    half(m, table + 72, 1);
    put(m, entry + 112, table + 72);
    put(m, entry + 116, table);
    put(m, entry + 156, 17);
    put(m, entry + 172, 65536);
    sample(10);
    auto *foe = e.opponent(6);
    assert(foe && foe->initial == 0 && foe->current == 1 && foe->dropSource() == 0 && foe->hp == 17);
    assert(!e.opponent(3) && !e.opponent(22));
    assert(!e.defense(6) && !e.defense(22));
    constexpr unsigned person = 0x788030, articles = 0xa10020;
    put(m, 0x7047d4, articles);
    put(m, 0x7047d8, articles + 160 * Rules::itemCount);
    put(m, person + 92, 1u << 14);
    half(m, person + 264, 150);
    half(m, person + 288, 4);
    half(m, articles + 160 * 150 + 68, 4);
    put(m, entry + 136, person);
    sample(10);
    assert(e.defense(1) && e.defense(1)->head == 150 && e.defense(6));
    assert(e.defense(1)->check(Affinity::sleep, false)->percent == 15);
    assert(e.defense(6)->check(Affinity::sleep, false)->percent == 80);
    half(m, person + 264, 260);
    sample(10);
    assert(!e.defense(6) && !e.defense(1) && e.opponent(6));
    half(m, person + 264, 150);
    constexpr unsigned result = 0x748340;
    put(m, result + 36, 76);
    put(m, result + 40, 48);
    put(m, result + 52, 12);
    put(m, result + 56, 24);
    put(m, 0x79d9a0, entry);
    put(m, 0x79d9a4, entry);
    m[entry] = 0;
    put(m, entry + 156, 0);
    sample(32);
    assert(!e.settlement);
    sample(33);
    assert(!e.opponent(6) && e.settlement && e.settlement->experience == 76 && e.settlement->gold == 48);
    assert(e.settlement->drop == 12 && e.settlement->recruit == 24);
    assert(e.settlement->lootSource == 0 && e.settlement->recruitSource == 1);
    put(m, result + 56, UINT32_MAX);
    put(m, 0x79d9a0, UINT32_MAX);
    sample(33);
    assert(e.settlement && !e.settlement->recruit && !e.settlement->recruitSource);
    put(m, result + 52, 260);
    sample(33);
    assert(!e.settlement);
    put(m, result + 52, 12);
    sample(34);
    assert(!e.settlement);
    m[entry] = 1;
    put(m, entry + 172, 0);
    sample(10);
    assert(e.opponent(6)->dropSource() == 1);
    put(m, 0x748580 + 480 + 124, 1);
    sample(10);
    assert(e.opponent(6)->current == 1 && e.opponent(6)->initial == 0);
    put(m, 0x748580 + 480 + 124, 2);
    sample(10);
    assert(!e.opponent(6));
    put(m, 0x748580 + 480 + 124, 0);
    put(m, entry + 112, UINT32_MAX);
    sample(10);
    assert(!e.opponent(6));
    assert(e.step == BattleStep::strategy && !e.choosing);
    put(m, 0x7047ac, 1);
    sample(12);
    assert(e.choosing->record == 1 && e.highlightedGroup == 1 && !e.confirmed[0]);
    sample(11);
    assert(e.commandWindow == 15);
    assert(!e.highlightedGroup && !r.choice(e.stamp, *e.choosing));
    half(m, actors + 206, 1);
    half(m, actors + 208, 34);
    half(m, actors + 210, 2);
    half(m, actors + 222, 0xffff);
    half(m, actors + 300 + 206, 8);
    sample(16);
    assert(e.commandWindow == 13);
    sample(12);
    auto source = *e.choosing;
    sample(27);
    assert(!e.confirmed[1] && r.choice(e.stamp, source)->group == 1);
    put(m, turn + 232, 4);
    put(m, q, 0);
    put(m, q + 4, 34);
    put(m, q + 12, 2);
    put(m, q + 16, 6);
    put(m, q + 20, 12);
    put(m, q + 24, 0);
    put(m, q + 28, 34);
    put(m, q + 40, UINT32_MAX);
    half(m, actors + 210, 6);
    sample(29);
    r.observe(e);
    auto t = e.stamp;
    auto *o = r.choice(t, source);
    assert(o && o->group == 1 && !o->ally && o->id == 34);
    auto &a = *e.playing;
    assert(a.source == source && a.id == 34 && a.effects().size() == 2 && a.effects()[0].source == source);
    assert(a.queue[0].target->index == 6 && a.queue[0].value == 12 && !a.queue[1].target);
    f.step();
    sample(29);
    assert(!r.choice(e.stamp, source) && !r.choice(t, source));
    put(m, turn + 232, 1);
    sample(29);
    assert(!e.playing);
    half(m, 0x747ea4, 1);
    sample(17);
    assert(e.highlightedAlly->record == 0);
    half(m, actors + 210, 1);
    half(m, actors + 222, 3);
    sample(27);
    assert(e.confirmed[0]->ally->index == 1 && !e.confirmed[0]->group);
    half(m, actors + 206, 3);
    half(m, actors + 214, 5);
    sample(27);
    assert(e.confirmed[0]->itemSlot == 5);
    s.reset();
    put(m, turn + 232, 4);
    put(m, q + 4, 4096 + 34);
    sample(29);
    assert(!r.choice(e.stamp, source) && e.playing->kind == OrderKind::item && e.playing->id == 34);
    assert(!e.playing->policy);
    put(m, q, 6);
    put(m, q + 4, 24);
    half(m, entry + 206, 1);
    half(m, entry + 230, 69);
    sample(29);
    assert(e.playing->policy == 69 && e.playing->id == 24);
    put(m, entry + 172, 65536);
    sample(29);
    assert(!e.playing->policy);
    put(m, entry + 172, 0);
    half(m, entry + 230, 103);
    sample(29);
    assert(!e.playing->policy);
    half(m, entry + 206, 6);
    half(m, entry + 224, 211);
    sample(29);
    assert(e.playing->policy == 103 && e.playing->kind == OrderKind::gesture && !e.playing->id);
    half(m, entry + 224, 212);
    sample(29);
    assert(!e.playing->policy);
    put(m, q + 12, 289);
    assert(!s.encounter(f.step(), e) && !e.playing && !e.stamp.generation);
    assert(!s.encounter(t, e));
}
void treasureTest() {
    Instruction step{};
    step.opcode = 228;
    step.operands = {4, 0, 6100, 100, 0, 650};
    auto coin = Treasure::read(step);
    assert(coin && coin->kind == Treasure::Kind::gold && coin->amount == 100 && coin->object == 4);
    Story s{};
    Supplies items{};
    using R = PropAccess::Result;
    PropAccess chest{26, coin};
    assert(!chest.check(s, items) && !coin->depleted(s));
    s.stamp = items.stamp = Stamp{1, 10, 2};
    assert(chest.check(s, items) == R::missingFlag && coin->depleted(s) == false);
    s.banks[650 / 8] |= 1u << (650 % 8);
    assert(chest.check(s, items) == R::accepted && coin->depleted(s) == false);
    s.banks[6100 / 8] |= 1u << (6100 % 8);
    assert(chest.check(s, items) == R::accepted && coin->depleted(s) == true);
    PropAccess door{15};
    assert(door.check(s, items) == R::noKey);
    items.bag.push_back({208, 1});
    assert(door.check(s, items) == R::wrongKey);
    items.party.emplace_back().stats.items[0] = 209;
    assert(door.check(s, items) == R::wrongKey);
    items.keysFromReserve = true;
    assert(door.check(s, items) == R::accepted);
    door.type = 17;
    assert(door.check(s, items) == R::wrongKey);
    items.bag.push_back({210, 1});
    assert(door.check(s, items) == R::accepted);
    items.stamp.sequence++;
    assert(!door.check(s, items));
    step.opcode = 190;
    step.operands[3] = 1;
    assert(Treasure::read(step)->monster() == 69);
    step.opcode = 130;
    assert(Treasure::read(step)->kind == Treasure::Kind::item);
    step.operands[2] = 10240;
    assert(!Treasure::read(step));
    assert(!Treasure::decode(0, 5, -32769));
}
} // namespace

int main() {
    frameTest(editions[0]);
    {
        Instruction i{};
        i.opcode = 409;
        assert(!classified(i));
        i.literal = "CACHEFREE";
        assert(std::get<ResourceEvent>(fieldEvent(i)).kind == ResourceEvent::Kind::flush);
        i.literal = "data";
        assert(std::get<ResourceEvent>(fieldEvent(i)).resource == i.literal);
        i.opcode = 389;
        i.operands = {11, 12, 13};
        assert(std::get<ScriptVariables>(fieldEvent(i)).count == 3);
        i.operands[2] = 64;
        assert(!classified(i));
        i.opcode = 283;
        i.operands[0] = 31;
        assert(std::get<Routine>(fieldEvent(i)).kind == Routine::Kind::restoreOrder);
        i.operands[0] = 99;
        assert(!classified(i));
        i.opcode = 187;
        assert(std::get<FieldCommand>(fieldEvent(i)).value == 0);
        i.opcode = 236;
        assert(std::get<ReactionEvent>(fieldEvent(i)).key == 12);
        i.opcode = 1;
        assert(std::get<ScriptControl>(fieldEvent(i)).ticks == 99);
        i.opcode = 149;
        assert(std::get<BattleRequest>(fieldEvent(i)).id == 99);
        i.opcode = 66;
        i.format = "hff";
        i.operands = {5, std::bit_cast<unsigned>(2.5f), std::bit_cast<unsigned>(90.f)};
        auto d = std::get<Direction>(fieldEvent(i));
        assert(d.value == 2.5f && std::abs(*d.radiansPerTick() - 1.5707963f) < 1e-6f);
        i.opcode = 65535;
        assert(!classified(i));
        i.opcode = 283;
        i.operands[0] = 18;
        assert(std::get<SoundEvent>(fieldEvent(i)).kind == SoundEvent::Kind::deferredEffect);
        i.opcode = 284;
        i.operands = {3, 0x8000, 2};
        auto effect = std::get<FocusEffect>(fieldEvent(i));
        assert(!effect.release && effect.ticks == 1 && effect.endIntensity == .5f &&
               effect.subjects[1].kind == Subject::Kind::formation);
        i.opcode = 285;
        effect = std::get<FocusEffect>(fieldEvent(i));
        assert(effect.release && effect.ticks == 1 && effect.intensity == 1 && effect.endRadius == 300);
        i.operands[0] = 4;
        assert(!classified(i));
        i.opcode = 292;
        i.operands = {2, 2};
        assert(Direction::read(i)->mode == 6);
        i.operands[1] = 5;
        assert(Direction::read(i)->kind == Direction::Kind::propMode);
        i.opcode = 302;
        i.format = "hhfffb";
        i.operands = {1, 0x8000, 0, std::bit_cast<unsigned>(5.f), std::bit_cast<unsigned>(6.f), 0};
        auto link = Direction::read(i);
        assert(link && link->other->id == 0 && link->xyz[1] == 5 && link->xyz[2] == 6);
        i.opcode = 407;
        i.operands = {1, 0};
        assert(Direction::read(i)->mode);
    }
    resistanceTest();
    treasureTest();
    creditTest();
    scenarioTest();
    battleTableTest();
    routeTest();
    for (auto edition : editions) {
        Fixture f(edition);
        constexpr unsigned caps = storyData | fieldData | lineData | encounterData | scriptData | rulesData |
                                  stageData | suppliesData | bestiaryData | travelData;
        assert((f.session.capabilities() & caps) == caps);
        rulesTest(edition);
        programTest(edition);
        reactionTest(edition);
        servicesTest(edition);
        suppliesTest(edition);
        travelTest(edition);
        storyTest(f);
        fieldTest(f);
        extensionTest(f);
        lineTest(f);
        bestiaryTest(edition);
        battleTest(edition);
    }
}
