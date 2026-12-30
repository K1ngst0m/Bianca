#pragma once
#include "family_events.hpp"
#include "story.hpp"

namespace bianca::detail {
// A resident in the upstairs bedroom. This actor is available on the
// other two marriages as well. It owns neither a party record nor a
// permanent flag. A return visit rebuilds its conversation for that day.
struct Household {
    using M = Milestone;
    using Event = GuestScene;
    static constexpr unsigned follow = 44;
    static constexpr unsigned slot = GuestEvents::table, home = GuestEvents::home;
    // In the deluxe suite every prop is in use. Extend the loaded cast
    // after Nera has appeared, retaining every original object and entry.
    template <class Paint, class Text>
    static void cabin(uint8_t *ram, bool free, Paint paint, Text text) {
        using A = GuestActor;
        Memory m{{ram, 0x2000000}};
        constexpr unsigned key = 10, model = 86, srcSize = 0xb00, dest = A::tower;
        const unsigned n = m.word(slot + 17256), actors = m.word(0x7fb7b8);
        if (A::cabin(m)) {
            if (n == 2 && m.word(slot + 192 + 144) == key && m.word(slot + 192 + 148) == model &&
                m.word(slot + 192 + 184) < actors && actors <= 256)
                GuestEvents::dress(ram, m, m.word(slot + 192 + 184), true, paint);
            return;
        }
        if (!free || guest.image || n != 1 || actors != 5 || m.word(slot + 144) ||
            m.word(slot + 148) != model || m.word(home + 772) != key || m.half(home + 776) != 0x3ff)
            return;
        const unsigned b = m.word(A::program);
        const unsigned code = FamilyEvents::program(m, srcSize, 63, 0x78dc2f65);
        if (!code || code != b + 0x3b0 || m.word(b + 288) != model || m.word(b + 348) != b + 0x3a0 ||
            (m.word(A::roomStamp) != A::magic &&
             std::any_of(ram + A::roomStamp, ram + dest + A::cabinSize, [](uint8_t v) { return v != 0; })))
            return;
        SceneBank bank{m, 0, {}};
        if (!bank.read() || bank.rows.size() != 3)
            return;
        for (unsigned id = 201; id <= 203; ++id) {
            unsigned native = 35006 + id - 201;
            if (!bank.rows.contains(native) || !bank.set(native, text(id), id))
                return;
        }
        Event talk(0x90);
        talk.op(21);
        talk.byte(2);
        talk.op(12);
        talk.flag(2, 12);
        for (unsigned id : {266u, 267u}) {
            if (!bank.set(SceneBank::extra + id, text(id), id))
                return;
            talk.say(SceneBank::extra + id);
        }
        talk.finish();
        talk.op(165);
        talk.op(key);
        talk.flag(2, 12, false);
        talk.end();
        GuestEvents::Plan plan{m, code, bank.original, {}, {}};
        if (talk.bytes.size() > 0x30 || !plan.install(bank))
            return;

        // Insert one descriptor and one Talk entry, then the new script
        // before the collision shapes. Offset operands inside the old
        // program remain relative to its unchanged first instruction.
        std::vector<uint8_t> body(A::cabinSize + 16);
        auto data = body.data() + 16;
        auto put = [&](int at, unsigned v) { std::memcpy(data + at, &v, 4); };
        std::memcpy(data - 16, ram + b - 16, 16 + 0x3a0);
        put(-4, A::cabinSize);
        put(16, key + 1);
        put(20, dest + 0x3f0);
        std::memcpy(data + 0x3a0, ram + b + 288, 64);
        constexpr std::array<float, 4> pose{59, 0, 14, 180};
        std::memcpy(data + 0x3a8, pose.data(), 12);
        put(348, dest + 0x3e0);
        put(0x3dc, dest + 0x3e8);
        std::memcpy(data + 0x3e0, ram + b + 0x3a0, 8);
        put(0x3e8, 1);
        put(0x3ec, talk.origin);
        std::memcpy(data + 0x3f0, ram + code, 0x90);
        std::memcpy(data + 0x480, talk.bytes.data(), talk.bytes.size());
        std::memcpy(data + 0x4b0, ram + b + 0x440, srcSize - 0x440);
        for (unsigned i = 1; i < key; ++i) {
            unsigned at = 288 + 64 * i + 52, shape = m.word(b + at) - b;
            if (shape < 0x440 || shape > srcSize - 0x120 || m.word(b + shape) != 0x2a54412a ||
                m.word(b + shape + 80) != b + shape + 96 || m.word(b + shape + 84) != b + shape + 224)
                return;
            put(at, dest + shape + 0x70);
            for (unsigned field : {80u, 84u})
                put(shape + 0x70 + field, dest + 0x70 + m.word(b + shape + field) - b);
        }
        plan.writes.emplace_back(dest - 16, std::move(body));
        Event stamp(0), root(0), program(0);
        stamp.value(A::magic);
        plan.writes.emplace_back(A::roomStamp, stamp.bytes);
        root.value(dest);
        root.value(key + 1);
        root.op(0x7ff);
        plan.put(A::program, root.bytes);
        program.value(dest + 0x3f0);
        plan.put(0x704d34, program.bytes);
        guest = {b, n, actors, model, key, 0, pose, std::move(plan.writes)};
    }
    static bool hearsNews(std::string_view area) {
        return area == "sekyf1" || area == "dfb1" || area == "mhm3f1" || area == "mhyf2" || area == "mhout" ||
               area == "cdf4" || area == "mimf1";
    }
    // These lines belong to the people who know the sisters. Keep the
    // room's choice of resident, day/night variant and story gate. In
    // particular, a mention of Debora does not imply she is the bride.
    template <class Text> static bool neighbors(SceneBank &bank, std::string_view area, Text text) {
        auto after = [&](unsigned key, unsigned id) { return bank.follow(key, text(id), id); };
        auto replace = [&](unsigned key, unsigned id) {
            return bank.rows.contains(key) && bank.set(key, text(id), id);
        };
        if (area == "sekyf1")
            return after(6020, 9377);
        if (area == "dfb1")
            return after(6427, 10114);
        if (area == "mhm3f1")
            return replace(6344, 9834) && replace(6579, 10329) && after(6485, 10369);
        if (area == "mhyf2")
            return after(6337, 10378) && after(7232, 11414);
        if (area == "mhout")
            return after(7218, 11413);
        if (area == "mhm1f2")
            return after(6247, 9873) && after(6247, 9887) && after(6538, 10380);
        if (area == "cdf4")
            return replace(11255, 16262) && after(11255, 16570);
        if (area == "mhm1f1")
            return replace(23800, 27073) && after(23800, 27336) && replace(23801, 27074) &&
                   after(23802, 27337);
        return area == "mimf1" && replace(23893, 27166);
    }
    template <class Text> static void news(uint8_t *ram, std::string_view area, Text text) {
        Memory m{{ram, 0x2000000}};
        if (SceneBank::installed(m, m.word(SceneBank::pointer)))
            return;
        SceneBank bank{m, 0, {}};
        std::vector<uint8_t> buffer;
        if (bank.read() && neighbors(bank, area, text) && bank.encode(buffer))
            SceneBank::commit(ram, buffer);
    }
    // The two casts have disjoint entry ranges. Build all replies in a
    // transaction so a missing page leaves the native script untouched.
    template <class Text>
    static void conversation(GuestEvents::Plan &p, SceneBank &bank, unsigned key, const Story &story,
                             std::span<const Member> group, Text text) {
        const unsigned entry = key ? 255 : 0, end = key ? 462 : 167;
        auto has = [&](unsigned n) {
            return std::any_of(group.begin(), group.end(), [n](const auto &a) { return a.record == n; });
        };
        auto line = [&](Event &s, unsigned id) {
            if (!bank.set(FamilyEvents::extra + id, text(id), id))
                p.fit = false;
            s.say(FamilyEvents::extra + id);
        };
        auto on = [&](M id) { return story.test(id) == true; };
        Event open(entry), again(entry + follow), yes(entry + 72), kin(entry + 110), done(entry + 142);
        open.op(21);
        open.byte(2);
        open.op(12);
        open.flag(2, 12);
        if (on(M::endingJourney)) {
            line(open, 27384);
            line(open, 27385);
        } else if (on(M::secondGeneration)) {
            if (has(5)) {
                for (unsigned i = 24344; i <= 24347; i++)
                    line(open, i);
            } else {
                line(open, 24339);
                line(open, on(M::floraRoute) ? 24341 : 24340);
                line(open, 24342);
            }
            if (on(M::watchtowerVictory)) {
                line(again, 24364);
                again.question(yes.origin);
                line(again, 24373);
                line(yes, 24365);
                line(yes, 24366);
                if (has(6) || has(7)) {
                    line(yes, 24367);
                    yes.question(kin.origin);
                    line(yes, 24371);
                    line(kin, 24368);
                    if (on(M::floraRoute)) {
                        line(kin, 24369);
                        line(kin, 24370);
                    }
                }
            } else {
                line(again, 24349);
                again.question(yes.origin);
                line(again, 24352);
                line(yes, 24350);
                line(yes, 24351);
            }
        } else if (on(M::spouseJoined)) {
            if (on(M::floraRoute)) {
                line(open, 12337);
                open.question(yes.origin);
                line(open, 12339);
                line(yes, 12338);
            } else {
                line(open, 12024);
                line(open, 12025);
            }
        } else if (on(M::spouseChosen)) {
            line(open, 11467);
            line(open, 11468);
        } else if (has(2)) {
            line(open, 10376);
        } else {
            bool fire = on(M::fireRing);
            bool water = on(M::waterRing) && !text(11417).empty();
            for (unsigned i = 0; i < 3; i++)
                line(open, (water ? 11417 : fire ? 10372 : 9876) + i);
            line(again, water ? 11421 : fire ? 10382 : 9880);
            again.question(yes.origin);
            line(again, water ? 11423 : fire ? 10385 : 9882);
            line(yes, water ? 11422 : fire ? 10383 : 9881);
        }
        if (again.pc() == again.origin)
            again.end();
        for (auto s : {&open, &again, &yes})
            s->jump(done.origin);
        done.finish();
        done.op(165);
        done.op(key);
        done.flag(2, 12, false);
        done.end();
        p.script(open, again.origin);
        p.script(again, yes.origin);
        p.script(yes, kin.origin);
        p.script(kin, done.origin);
        p.script(done, end);
    }
    template <class Paint, class Text>
    static void visit(uint8_t *ram, const Story &story, std::span<const Member> group, bool free, Paint paint,
                      Text text) {
        Memory m{{ram, 0x2000000}};
        if (GuestActor::saved(m) || story.test(M::adulthood) != true ||
            story.test(M::suitorMeeting) != true || m.word(0x7b7840) != GuestEvents::hall)
            return;
        auto base = m.word(GuestActor::program);
        if (base < 0x480010 || base > m.bytes.size() - 0x3560 || m.word(base - 4) != 0x3560 ||
            m.word(base + 20) != base + 0x15d0 || m.word(base + 20) != m.word(0x704d34))
            return;
        unsigned count = m.word(slot + 17256), actors = m.word(0x7fb7b8);
        if (count > 24 || actors >= 255)
            return;
        bool first = ram[home + 776] & 7;
        unsigned key = first ? 4 : 0;
        unsigned def = base + 288 + key * 64;
        if (SceneBank::installed(m, m.word(SceneBank::pointer))) {
            for (unsigned i = 0; i < count; ++i) {
                auto row = slot + 192 * i, id = m.word(row + 144), index = m.word(row + 184);
                if ((id != 0 && id != 4) || m.word(row + 148) != 74 || index >= actors ||
                    m.word(GuestEvents::player + index * 992 + 288) != 74)
                    continue;
                GuestEvents::dress(ram, m, index, false, paint);
                // After reading the opening, use the follow-up questions
                // for this visit. This jump lives in the room program and
                // travels in snapshots without claiming a story flag.
                auto channel = home + 816 + 25608 + 72 * 33;
                auto entry = id ? 255u : 0u;
                if (ram[channel + 5] && m.word(channel + 12) == entry && m.word(channel + 8) > entry + 10) {
                    auto start = m.word(base + 20) + entry;
                    if (m.half(start + 10) == 33 && m.word(start + 12) >= FamilyEvents::extra &&
                        m.half(start + follow) == 33) {
                        Event again(0);
                        again.jump(entry + follow);
                        std::memcpy(ram + start + 10, again.bytes.data(), again.bytes.size());
                    }
                }
                return;
            }
            return;
        }
        // Wait until the map has selected its normal cast. Only use
        // dialogue slots belonging to the other, mutually exclusive cast.
        if (!free || guest.image || (first ? (ram[home + 776] & 0xf0) : (ram[home + 776] & 7)) ||
            m.word(def) != (first ? 79u : 30u) || m.word(def + 56) != 1)
            return;
        auto program = FamilyEvents::program(m, 0x3560, 2478, 0x15345fb6);
        unsigned entry = first ? 255 : 0;
        if (!program || m.word(def + 60) != program - (first ? 176 : 240) ||
            m.word(m.word(def + 60) + 4) != entry)
            return;

        for (unsigned i = 0; i < count; i++) {
            unsigned id = m.word(slot + 192 * i + 144);
            if (first ? (id >= 4 && id <= 7) : id < 3)
                return;
        }
        SceneBank bank{m, 0, {}};
        if (!bank.read())
            return;
        GuestEvents::Plan p{m, program, bank.original, {}, {}};
        conversation(p, bank, key, story, group, text);
        if (!p.fit)
            return;
        std::array<float, 4> pose{101, 0, -6, 270};
        Event actor(0);
        actor.value(74);
        actor.op(74);
        actor.op(1);
        for (unsigned i = 0; i < 3; i++)
            actor.number(pose[i]);
        actor.number(0);
        actor.number(pose[3]);
        actor.number(0);
        p.put(def, actor.bytes);
        p.put(home + 776, {uint8_t(ram[home + 776] | (1 << key))});
        std::vector<uint8_t> out;
        if (!p.fit)
            return;
        // Missing or oversized optional lines must not displace the resident.
        bool extended = false;
        if (!text(9873).empty()) {
            auto withNews = bank;
            extended = neighbors(withNews, "mhm1f2", text) && withNews.encode(out);
        }
        if (!extended && !bank.encode(out))
            return;
        p.writes.emplace_back(SceneBank::start, std::move(out));
        Event pointer(0);
        pointer.value(SceneBank::header);
        p.put(SceneBank::pointer, pointer.bytes);
        if (!p.fit)
            return;
        guest = {base, count, actors, 74, key, 0, pose, std::move(p.writes)};
        std::fprintf(stderr, "[party] Upstairs encounter, resident %u\n", key);
    }
};
} // namespace bianca::detail
