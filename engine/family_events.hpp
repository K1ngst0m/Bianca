#pragma once
#include "guest_events.hpp"
#include "item_table.hpp"
#include "scene_bank.hpp"
#include "script_reader.hpp"

namespace bianca::detail {
// Message keys follow the local editions. A value in the guest namespace
// can be referenced only by commands we add, never by the unmodified game.
struct FamilyEvents {
    static constexpr unsigned extra = SceneBank::extra;
    using Plan = GuestEvents::Plan;
    using Event = GuestScene;
    static unsigned program(Memory m, unsigned size, unsigned len, unsigned hash, unsigned prepared = 0) {
        auto b = m.word(GuestActor::program);
        if (b < 0x480010 || b > m.bytes.size() - size || m.word(b - 16) != 0x54534341 ||
            m.word(b - 4) != size)
            return 0;
        auto p = m.word(b + 20);
        if (len > size || p != m.word(0x704d34) || p < b || p > b + size - len)
            return 0;
        unsigned value = companionHash(m.bytes.subspan(p, len));
        return value == hash || (prepared && value == prepared) ? p : 0;
    }
    // The DS tower has an extra treasure on the west staircase. The
    // corresponding PS2 landing already has a working box and a collision
    // mesh. Keep that reward and let the field VM handle the additional
    // chest, including inventory limits, the lid and the normal save bit.
    static void towerChest(uint8_t *ram, Memory m, unsigned b, unsigned code) {
        using A = GuestActor;
        constexpr unsigned srcSize = 0x8a0, bank = A::roomStamp, dest = A::tower;
        constexpr unsigned program = dest + 0x2d0, before = 0x260;
        constexpr unsigned root = 392, hook = 1263;
        if (code != b + 0x290 || m.word(b - 4) != srcSize || m.word(b + 16) != 5 ||
            m.word(b + 32) != root || m.word(b + 0x220) != 767 ||
            m.word(b + 0x254) != b + 0x780 || m.word(b + 0x780) != 0x2a54412a ||
            m.word(b + 0x7d0) != b + 0x7e0 || m.word(b + 0x7d4) != b + 0x860 ||
            companionHash(m.bytes.subspan(code, hook)) != 0xbb8f7b24 || !ItemTable::local(m))
            return;
        for (unsigned i : {0u, 1u, 3u}) {
            unsigned slot = i == 3 ? 2 : i;
            if (m.word(b + 288 + 64 * i + 60) != b + before + slot * 16)
                return;
        }
        if (m.word(bank) != A::magic &&
            std::any_of(ram + bank, ram + dest + A::size, [](uint8_t x) { return x != 0; }))
            return;
        Event offer(hook);
        offer.op(130);
        offer.op(5);
        offer.byte(0);
        offer.op(6707);
        offer.op(ItemTable::count + 1);
        offer.jump(root);
        if (offer.pc() != 1278)
            return;
        auto put = [&](unsigned at, unsigned v) { std::memcpy(ram + at, &v, 4); };
        put(bank, A::magic);
        std::memcpy(ram + dest - 16, ram + b - 16, 16 + before);
        put(dest - 4, A::size);
        put(dest + 16, 6);
        put(dest + 20, program);
        put(dest + 32, hook);
        std::memcpy(ram + dest + before, ram + b + 0x220, 64);
        // Place it one bay to the right, clear of both stairs.
        put(dest + before + 8, std::bit_cast<unsigned>(-114.f));
        put(dest + before + 16, std::bit_cast<unsigned>(14.f));
        for (unsigned i : {4u, 5u})
            put(dest + 288 + 64 * i + 52, A::shelfShape);
        std::memcpy(ram + dest + 0x2a0, ram + b + before, 48);
        for (unsigned i : {0u, 1u, 3u})
            put(dest + 288 + 64 * i + 60, dest + 0x2a0 + (i == 3 ? 2 : i) * 16);
        std::memcpy(ram + program, ram + code, hook);
        std::memcpy(ram + program + hook, offer.bytes.data(), offer.bytes.size());
        std::memset(ram + program + offer.pc(), 0, 2);
        std::memcpy(ram + A::shelfShape, ram + b + 0x780, srcSize - 0x780);
        put(A::shelfShape + 80, A::shelfShape + 96);
        put(A::shelfShape + 84, A::shelfShape + 224);
        put(A::program, dest);
    }
    // The room's first script runs before the first observable field
    // tick. Select residents here so the original scene creates both
    // people, with its usual animation, contact mesh and daily schedule.
    // No party or marriage flag is changed, including during a restore.
    static void prepareCast(uint8_t *ram, unsigned code) {
        Memory m{{ram, 0x2000000}};
        const unsigned b = m.word(GuestActor::program);
        if (b < 0x480010 || b > m.bytes.size() - 0x3560 || m.word(b - 16) != 0x54534341 ||
            m.word(b + 20) != code || !GuestActor::saved(m) || !(ram[0x84ca80] & 4))
            return;
        if (code == b + 0x290 && (ram[0x84ca80] & 64))
            return towerChest(ram, m, b, code);
        if (!(ram[0x84ca80] & 64)) {
            if (code == b + 0x15d0 && m.word(b - 4) == 0x3560 &&
                companionHash(m.bytes.subspan(code, 1513)) == 0xffdf5903)
                ram[code + 1396] = 22;
        } else if (code == b + 0xa90 && m.word(b - 4) == 0x2cb0 &&
                   companionHash(m.bytes.subspan(code, 5354)) == 0xe8a647c2) {
            for (unsigned pc : {2162u, 2205u}) {
                Event branch(pc);
                branch.jump(pc + 9);
                branch.op(118);
                branch.byte(0);
                std::memcpy(ram + code + pc, branch.bytes.data(), branch.bytes.size());
            }
        }
    }
    // The first gathering runs on its own thread. The bride-selection
    // sequence is unreachable until both rings have been recovered. Use
    // that dormant space and return before the guests take their seats.
    template <class Text> static void invitation(uint8_t *ram, Text text) {
        Memory m{{ram, 0x2000000}};
        constexpr unsigned fiber = GuestEvents::home + 816 + 25608 + 72;
        if (!ram[fiber + 5] || m.word(fiber + 12) != 5653 || m.word(fiber + 8) < 5658 ||
            m.word(fiber + 8) > 5815 || SceneBank::installed(m, m.word(SceneBank::pointer)))
            return;
        auto entry = program(m, 0x6600, 10642, 0x633aa27a);
        if (!entry)
            return;
        constexpr unsigned sister = GuestEvents::adult;
        auto cast = m.word(GuestActor::program) + 288;
        auto def = cast + 64 * sister;
        if (m.word(def) != 79 || m.word(cast + 64 * 5) != 74 ||
            (ram[GuestEvents::home + 776 + sister / 8] & (1u << (sister % 8))))
            return;
        SceneBank bank{m, 0, {}};
        if (!bank.read() || !bank.rows.contains(6204))
            return;
        for (unsigned id : {9858u, 9859u, 9861u, 9862u, 9863u, 9865u, 9866u, 9868u, 9870u})
            if (!bank.set(id == 9870 ? 6204 : extra + id, text(id), id))
                return;
        Plan p{m, entry, bank.original, {}, {}};
        // Use the same landing and steps as her sister, never her
        // instance or contact program. Let the normal VM load both.
        auto landing = cast + 64 * 5;
        p.put(def, {ram + landing, ram + landing + 60});
        Event start(5815), scene(2014);
        start.jump(scene.origin);
        p.script(start, 5823);
        auto face = [&](unsigned a, unsigned b) {
            scene.op(161);
            scene.op(a);
            scene.op(b);
            scene.op(156);
            scene.op(a);
        };
        auto twoShot = [&](float x, float y, float z, float aim, float depth) {
            scene.op(111);
            scene.op(20);
            for (float f : {x, y, z, aim, 10.f, depth})
                scene.number(f);
            scene.byte(1);
        };
        scene.op(32);
        scene.op(sister);
        scene.pace(sister, 1.5f);
        scene.walk(sister, 30, 110, 12);
        scene.walk(sister, 30, 102, 12);
        scene.walk(sister, 30, 90);
        scene.walk(sister, 30, 80);
        scene.walk(sister, -42, 80);
        twoShot(20, 40, -8, 20, 85);
        scene.wait(34);
        twoShot(-60, 37, 5, -56, 79);
        scene.reached(sister);
        scene.turn(sister, 0);
        scene.say(extra + 9858);
        scene.say(extra + 9859);
        scene.finish();
        face(4, sister);
        for (unsigned id = 9861; id <= 9863; ++id)
            scene.say(extra + id);
        scene.finish();
        face(sister, 4);
        scene.say(extra + 9865);
        scene.say(extra + 9866);
        scene.finish();
        scene.walk(sister, 30, 80);
        scene.walk(sister, 30, 90);
        scene.walk(sister, 30, 102, 12);
        scene.walk(sister, 30, 110, 12);
        scene.walk(sister, 18, 110, 18);
        scene.wait(21);
        scene.turn(4, 0);
        scene.say(extra + 9868);
        scene.finish();
        scene.reached(sister);
        scene.leave(sister);
        scene.bytes.insert(scene.bytes.end(), ram + entry + 5815, ram + entry + 5823);
        scene.jump(5823);
        p.script(scene, 2824);
        std::vector<uint8_t> out;
        if (!p.fit || !bank.encode(out))
            return;
        for (auto &[addr, b] : p.writes)
            std::memcpy(ram + addr, b.data(), b.size());
        SceneBank::commit(ram, out);
        std::fprintf(stderr, "[party] Debora at the suitor meeting\n");
    }
    // The ballroom casts an independent pair of residents. Move the roles
    // together, including the initial facing, the motion barrier and the
    // animation reset before each turn. The camera, chorus and credits keep
    // their original timing. Shared cues already affect both dancers.
    static void ballroom(Plan &p, unsigned code) {
        constexpr unsigned bride = 81, hero = 84;
        auto swap = [&](unsigned pc, unsigned op, unsigned from) {
            if (p.m.half(code + pc) != op || p.m.half(code + pc + 2) != from) {
                p.fit = false;
                return;
            }
            p.put(code + pc + 2, {uint8_t(from == hero ? bride : hero)});
        };
        // The procession walks to the dance floor independently of the
        // direct placement below. Mirror the aisle turns, keeping the
        // invitation, each walker's depth and the children's paths intact.
        for (unsigned pc : {16741u, 16961u, 17075u, 17107u}) {
            auto a = code + pc, b = a + 16;
            if (p.m.half(a) != 45 || p.m.half(b) != 45 ||
                p.m.half(a + 2) != hero || p.m.half(b + 2) != (pc == 16741 || pc == 17107 ? bride : hero) ||
                (p.m.word(a + 4) ^ p.m.word(b + 4)) != 0x80000000u) {
                p.fit = false;
                return;
            }
            p.put(a + 7, {p.m.bytes[b + 7]});
            p.put(b + 7, {p.m.bytes[a + 7]});
        }
        swap(17143, 48, bride);
        swap(17155, 48, hero);
        swap(25269, 29, hero);
        swap(25285, 157, hero);
        swap(25293, 29, bride);
        swap(25309, 157, bride);
        for (unsigned step : {26922u, 27094u, 27266u, 27438u}) {
            swap(step, 45, bride);
            swap(step + 16, 45, hero);
        }
        swap(29041, 155, bride);
        swap(29061, 333, bride);
        swap(29125, 162, hero);
        swap(29131, 68, bride);
    }
    // The bride's resident rig lacks the leader's arm clip. Sample the
    // partner's actual turn, including after a restore or a skipped draw.
    static float ballroomLift(Memory m) {
        if (m.string(0x7b7840, 16, true) != "cdf3b")
            return 0;
        constexpr unsigned dance = GuestEvents::home + 816 + 25608 + 72 * 15;
        if (!m.bytes[dance + 5] || m.word(dance + 8) != 29180)
            return 0;
        const auto code = m.word(0x704d34);
        if (code < 0x480000 || code > m.bytes.size() - 29189 ||
            m.half(code + 29125) != 162 || m.half(code + 29127) != 81 ||
            m.half(code + 29131) != 68 || m.half(code + 29133) != 84)
            return 0;
        const unsigned count = m.word(0x7fb7b8);
        if (count > 256)
            return 0;
        for (unsigned i = 0; i < count; ++i) {
            const unsigned a = GuestEvents::player + 992 * i;
            // The procession and party also contain the hero. Only the
            // independent dancer has a resident body and a running spin.
            if (m.word(a + 284) != 11 || m.word(a + 288) != 64 || !(m.word(a + 332) & 16))
                continue;
            const auto left = m.word(a - 640 + 40);
            if (left > 30)
                return 0;
            // The other leaders take six field steps to raise the hand
            // and reverse that motion over the last six steps.
            const float t = std::min({left, 30 - left, 6u}) / 6.f;
            return t * t * (3.f - 2.f * t);
        }
        return 0;
    }
    // The entrance has its own celebration. Leave the kiss cues alone.
    // Dormant cruise passenger scripts are not running during the ceremony.
    static void deck(Plan &p) {
        // During the wedding the later dance's two roles are unbound.
        // Use one for a blue-haired sister in the receiving line. The
        // original field loader owns the model and removes it on departure.
        auto npc = p.m.word(GuestActor::program) + 288 + 64 * 28;
        if (p.m.word(npc) != 64 || p.m.half(npc + 6) != 1 || p.m.word(npc + 56)) {
            p.fit = false;
            return;
        }
        Event role(0);
        role.value(74);
        role.op(74);
        role.op(1);
        for (float value : {24.f, 17.1f, -75.f, 0.f, 115.f, 0.f})
            role.number(value);
        p.put(npc, role.bytes);
        Event welcome(19);
        welcome.op(32);
        welcome.op(28);
        welcome.op(164);
        welcome.op(28);
        welcome.op(0);
        welcome.walk(0, 0, 126, 24.6f, true);
        welcome.jump(2323);
        p.script(welcome, 92);
        Event door(2303);
        door.jump(19);
        p.script(door, 2323);
        // Channel four is located at the altar. Trigger it when the
        // bride arrives there, in the aisle camera, then resume the vow.
        Event arrival(3076);
        arrival.jump(209);
        p.script(arrival, 3084);
        Event fire(209);
        fire.reached(0);
        fire.op(205);
        fire.byte(4);
        fire.value(1);
        fire.op(356);
        fire.op(2);
        fire.value(27);
        fire.value(0);
        fire.wait(30);
        fire.jump(3084);
        p.script(fire, 262);
        Event lane(4816);
        lane.walk(0x8000, -6, -73, 17.11f, true);
        lane.walk(0, 6, -73, 17.11f, true);
        p.script(lane, 4856);
        Event sister(107);
        sister.op(161);
        sister.op(0);
        sister.op(28);
        sister.op(161);
        sister.op(28);
        sister.op(0);
        sister.op(156);
        sister.op(28);
        sister.say(8076);
        sister.say(extra + 40077);
        sister.jump(4866);
        p.script(sister, 198);
        Event aisle(4860);
        aisle.jump(107);
        p.script(aisle, 4866);
    }
    // Both questions have their own No path. The first question repeats,
    // the second is a rebuke. Rejoin the unmodified recruit, ring exchange,
    // party and sound commands exactly once.
    static void morning(Plan &p) {
        Event start(3626);
        start.jump(426);
        p.script(start, 3632);
        Event scene(426);
        auto say = [&](Event &e, unsigned id) { e.say(extra + id); };
        for (unsigned k = 40091; k <= 40092; k++)
            say(scene, k);
        scene.question(486);
        say(scene, 40108);
        auto retry = scene.pc();
        say(scene, 40109);
        scene.question(520);
        scene.jump(retry);
        p.script(scene, 486);
        Event yes(486);
        say(yes, 40093);
        yes.jump(550);
        p.script(yes, 520);
        Event again(520);
        say(again, 40110);
        again.jump(550);
        p.script(again, 550);
        Event journey(550);
        for (unsigned k = 40094; k <= 40097; ++k)
            say(journey, k);
        journey.question(620);
        say(journey, 40104);
        say(journey, 40105);
        journey.jump(650);
        p.script(journey, 620);
        Event accept(620);
        say(accept, 40098);
        say(accept, 40099);
        accept.jump(650);
        p.script(accept, 650);
        Event join(650);
        join.op(337);
        join.byte(0);
        join.jump(3683);
        p.script(join, 717);
    }
    // Some conversations are dispatched by a field script rather than
    // the player's talk button. Keep their producers, the original random
    // draw and the message wait. Only consume the matched speaker's reply.
    template <class Text>
    static unsigned replies(Plan &p, SceneBank &bank, std::string_view area, const Text &text) {
        Scripts snapshot;
        if (!ScriptReader{p.m}.program(snapshot))
            return 0;
        auto &code = snapshot.program();
        Reactions reactions(code);
        unsigned changed = 0;
        for (auto &[key, r] : reactions.entries()) {
            if (!r.target || r.model() != 74)
                continue;
            auto line = code.at(*r.target);
            if (!line || line->opcode != 33 || line->operands[0] < 500000)
                continue;
            const unsigned id = line->operands[0];
            auto row = bank.rows.find(id);
            if (row == bank.rows.end() || !row->second.offset)
                continue;
            // Never cross a gameplay command, flag write or choice. These
            // require a separately authored event, as on the dock.
            auto end = code.at(line->next);
            while (end && end->opcode == 33 && end->operands[0] >= 500000)
                end = code.at(end->next);
            if (!end || end->opcode != 4 || !end->target)
                continue;
            auto wait = code.at(*end->target);
            if (!wait || wait->opcode != 35)
                continue;
            auto message = text.reaction(area, id);
            if (!message)
                continue;
            auto words = text(*message);
            if (words.empty() || !bank.set(id, std::move(words)))
                continue;
            for (unsigned j = 1; j < 12 && text.continues(*message + j); ++j)
                if (!bank.append(id, text(*message + j)))
                    p.fit = false;
            if (end->pc != line->next) {
                // The new row contains the whole speech. Jump over the
                // superseded pages, leaving other script entries intact.
                Event skip(line->next);
                skip.jump(end->pc);
                p.code = p.m.word(0x704d34);
                p.script(skip, line->next + 6);
            }
            ++changed;
        }
        return changed;
    }
    // Both introductions lead to the same question if either child is
    // travelling. The sister remembers the introduction on later visits.
    // Keep this bit beside the optional tower treasure, outside the
    // native household and quest ranges.
    static constexpr unsigned introduced = 6708;
    static void introduction(Plan &p) {
        constexpr unsigned resume = 1443;
        Event enter(1437), ask(426), yes(470);
        enter.jump(ask.origin);
        p.script(enter, resume);
        ask.op(2);
        ask.byte(0);
        ask.op(introduced);
        ask.value(resume);
        ask.say(extra + 24379);
        const unsigned again = ask.pc();
        ask.question(yes.origin);
        ask.say(extra + 24383);
        ask.say(extra + 24384);
        ask.jump(again);
        p.script(ask, yes.origin);
        for (unsigned id = 24380; id <= 24382; ++id)
            yes.say(extra + id);
        yes.flag(0, introduced);
        yes.jump(resume);
        p.script(yes, 510);
    }
    template <class Text>
    static bool install(uint8_t *ram, std::string_view area, Text text, bool journey, bool nextGeneration,
                        std::span<const Member> group) {
        Memory m{{ram, 0x2000000}};
        if (SceneBank::installed(m, m.word(SceneBank::pointer)))
            return true;
        SceneBank bank{m, 0, {}};
        if (!bank.read())
            return false;
        Plan p{m, 0, bank.original, {}, {}};
        unsigned used = 0;
        auto page = [&](unsigned native, unsigned ds) {
            if (native < extra && !bank.rows.contains(native))
                return;
            auto s = text(ds);
            if (s.empty() || !bank.set(native, std::move(s), ds))
                p.fit = false;
            ++used;
        };
        auto more = [&](unsigned key, unsigned ds) {
            if (bank.rows.contains(key) && !bank.append(key, text(ds), ds))
                p.fit = false;
        };
        auto range = [&](unsigned first, unsigned last, unsigned ds) {
            for (unsigned i = first; i <= last; i++)
                if (bank.rows.contains(i))
                    page(i, ds + i - first);
        };
        if (area == "world" && journey) {
            // These replies share a world script across continents. Its
            // once-only flag writes follow the speech and must still run.
            p.code = program(m, 0x3540, 12867, 0x5c089340);
            if (!p.code)
                return false;
            range(526764, 526765, 586343);
            range(526767, 526768, 586346);
            page(526770, 586349);
            page(526812, 586352);
            page(526814, 586354);
            more(526814, 586355);
            more(526814, 586356);
            page(526816, 586358);
            for (unsigned pc : {12443u, 12857u}) {
                Event skip(pc);
                skip.jump(pc + 6);
                p.script(skip, pc + 6);
            }
            for (unsigned i = 0; i < 3; ++i) {
                page(527047 + 2 * i, 526104 + 3 * i);
                more(527047 + 2 * i, 526105 + 3 * i);
            }
            range(527053, 527054, 526113);
            range(527065, 527066, 526116);
            range(527068, 527069, 526119);
            page(527071, 526122);
            page(527080, 526124);
            more(527080, 526125);
            range(527082, 527083, 526127);
            more(527083, 526129);
            page(527085, 526131);
            range(527095, 527096, 526133);
            range(527098, 527099, 526136);
        } else if (area == "medoc" && journey) {
            p.code = program(m, 0x2460, 4246, 0x6aaf49b3);
            if (!p.code)
                return false;
            page(503763, 505434);
            page(503767, 505436);
            // Her own recollection of boarding the ship. Do not ask
            // the other sister's question or execute its two answers.
            range(503771, 503774, 505454);
            Event recall(4204);
            recall.jump(4246);
            p.script(recall, 4210);
            page(503778, 505445);
            more(503778, 505446);
        } else if (area == "mhout") {
            // Use the local townspeople's own conversations before
            // the veil errand, and the send-off after the ceremony.
            page(7373, 11475);
            more(7373, 11476);
            range(7375, 7376, 11473);
            range(7380, 7381, 11480);
            range(8002, 8014, 40002);
            more(8008, 40224);
            page(8016, 40016);
            page(8018, 40018);
            range(8102, 8103, 40116);
            page(8113, 40127);
            more(8113, 40128);
        } else if (area == "mhyf2") {
            page(7386, 11484);
        } else if (area == "mhk1b" || area == "mhk1") {
            range(7406, 7407, 11493);
        } else if (area == "mhm3f1") {
            range(7389, 7390, 11487);
            page(7392, 11490);
            if (journey) {
                p.code = program(m, 0x1520, 294, 0xbca91ecf);
                if (!p.code)
                    return false;
                Event mother(226);
                mother.jump(235);
                p.script(mother, 235);
            }
        } else if (area == "mhm3f2" && journey) {
            // Andy is still free to court Nera. Never have him wish
            // a party member well as if she were his childhood friend.
            p.code = program(m, 0x12a0, 937, 0xc843e0d4);
            if (!p.code)
                return false;
            for (unsigned pc : {693u, 826u}) {
                Event andy(pc);
                andy.jump(pc + 9);
                p.script(andy, pc + 9);
            }
            ++used;
        } else if (area == "mey1f1b" && journey && !nextGeneration) {
            // The dancer encounter waits for an answer. A refusal
            // prompts a sterner question until the player agrees.
            p.code = program(m, 0x1a30, 1023, 0xe8182496);
            if (!p.code)
                return false;
            page(8659, 12590);
            for (unsigned id = 12591; id <= 12594; ++id)
                page(extra + id, id);
            Event start(954), again(966), first(930), end(990), skip(906);
            skip.jump(915);
            p.script(skip, 915);
            start.question(first.origin);
            start.jump(again.origin);
            first.say(extra + 12591);
            first.jump(1002);
            again.say(extra + 12592);
            again.say(extra + 12593);
            again.question(end.origin);
            again.jump(again.origin);
            end.say(extra + 12594);
            end.jump(1002);
            p.script(first, 948);
            p.script(start, again.origin);
            p.script(again, end.origin);
            p.script(end, 1002);
        } else if (area == "dhout" && journey) {
            range(9812, 9813, 15085);
        } else if (area == "dhb2" && journey) {
            page(9837, 15090);
            more(9837, 15091);
            range(9838, 9840, 15092);
            page(9842, 15096);
        } else if (area == "mjout" && journey) {
            range(10012, 10014, 15226);
        } else if (area == "mjyf1" && journey) {
            range(10038, 10040, 15233);
            more(10040, 15236);
            range(10042, 10045, 15238);
            more(10045, 15242);
        } else if (area == "miout") {
            range(12250, 12251, 14781);
        } else if (area == "mimf1") {
            range(7528, 7533, 11645);
            range(12283, 12284, 14786);
            range(23893, 23894, 27379);
            range(23881, 23886, 27370);
        } else if (area == "tbf10c") {
            // Separate dialogue when the rescuer is absent, fallen or
            // standing. Retain the real revival and transition to battle.
            page(11901, 16922);
            page(11902, 16888);
            page(11903, 16889);
            range(11905, 11908, 16891);
            range(11911, 11915, 16897);
        } else if (area == "cdm3f1") {
            // Sancho learns which family the visitor married into.
            range(10530, 10535, 15901);
        } else if (area == "cdf3b") {
            // Only the chosen guest uses this event plan. Verify the room
            // up to the end of the credits routine, before localized replies.
            if (auto code = program(m, 0xad00, 29189, 0x4ffcd24a))
                ballroom(p, code);
            range(10607, 10609, 15923);
            more(10607, 15974);
        } else if (area == "cdf4") {
            // The midwife, the first audience and the optional bedside
            // answers all use their own script keys. Preserve the wake,
            // name entry and retry commands between message ranges.
            range(10612, 10625, 15928);
            page(10627, 15943);
            range(10630, 10634, 15946);
            range(10684, 10704, 15953);
            more(10689, 15975);
            range(11137, 11138, 16544);
            page(11140, 16547);
            range(11215, 11234, 16549);
            range(11251, 11252, 16572);
            more(11252, 16574);
            range(11254, 11260, 16576);
            more(11260, 16583);
            more(11260, 16587);
            // Home after the rescue. The twins have separate interactions.
            // Do not make their mother say the daughter's lines.
            p.code = program(m, 0x6790, 4786, 0xdf81da13);
            if (!p.code)
                return false;
            range(22631, 22635, 25870);
            page(22641, 25879);
            range(22647, 22648, 25881);
            range(22708, 22711, 25884);
            range(22715, 22719, 25890);
            range(22929, 22932, 25884);
            range(22936, 22940, 25890);
            for (unsigned pc : {4207u, 4270u, 4392u, 4780u}) {
                unsigned end = pc + (pc == 4207 ? 12 : 6);
                Event skip(pc);
                skip.jump(end);
                p.script(skip, end);
            }
        } else if (area == "spf2b" && !journey) {
            p.code = program(m, 0x1a10, 1160, 0x25aa2175);
            if (!p.code)
                return false;
            page(8021, 40021);
            page(8024, 40024);
            // One fewer page in this scene. Skip the redundant call.
            Event skip(1109);
            skip.jump(1115);
            p.script(skip, 1115);
            range(8026, 8027, 40026);
            more(8026, 40225);
            more(8027, 40222);
        } else if (area == "spout2" && !journey) {
            p.code = program(m, 0x3690, 6251, 0x5f9ccff3);
            if (!p.code)
                return false;
            range(8046, 8076, 40046);
            more(8057, 40223);
            page(extra + 40077, 40077);
            range(8078, 8081, 40079);
            deck(p);
        } else if (area == "mhm2f1") {
            if (!journey) {
                p.code = program(m, 0x2cb0, 3952, 0x7cc62988);
                if (!p.code)
                    return false;
                range(8084, 8089, 40085);
                for (unsigned id = 40091; id <= 40110; ++id)
                    if (id != 40103 && id != 40106 && id != 40107)
                        page(extra + id, id);
                page(8098, 40100);
                range(8096, 8097, 40101);
                morning(p);
            } else {
                // The younger sister lives here with Andy. Restore both
                // roles, both contact scripts, the choreographed visit and
                // the celebration. Keep all global marriage flags intact.
                p.code = program(m, 0x2cb0, 5354, 0xe8a647c2, 0x64cc4704);
                if (!p.code)
                    return false;
                for (unsigned pc : {1163u, 1256u, 1610u, 2162u, 2205u, 4638u}) {
                    Event live(pc);
                    live.jump(pc + 9);
                    p.script(live, pc + 9);
                }
                auto has = [&](unsigned n) {
                    return std::any_of(group.begin(), group.end(), [n](auto &a) { return a.record == n; });
                };
                const bool children = has(6) || has(7);
                if (has(5)) {
                    range(21070, 21071, 24387);
                    for (unsigned id : {24389u, 24390u, 24391u})
                        more(21071, id);
                } else {
                    range(21070, 21071, 24375);
                    if (!children) {
                        more(21071, 24377);
                        more(21071, 24378);
                    }
                }
                if (children) {
                    for (unsigned id = 24379; id <= 24384; ++id)
                        page(extra + id, id);
                    introduction(p);
                }
                range(23842, 23844, 27358);
                more(23844, 27361);
                more(23844, 27362);
                range(23846, 23848, 27364);
            }
            range(8105, 8110, 40119);
        } else if (area == "mhm1f1" && journey) {
            p.code = program(m, 0x6600, 2830, 0x80922c96);
            if (!p.code)
                return false;
            // The two additional replies use the invitation's pre-ring
            // branch, unreachable once the family leaves on the errand.
            for (auto [pc, entry, id, line] :
                 {std::array{2477u, 19u, 8143u, 40141u}, std::array{2693u, 37u, 8178u, 40182u}}) {
                page(extra + line, line);
                Event original(pc);
                original.jump(entry);
                p.script(original, pc + 6);
                Event reply(entry);
                reply.say(id);
                reply.say(extra + line);
                reply.jump(pc + 6);
                p.script(reply, entry + 18);
            }
            range(21016, 21017, 24358);
            if (!text(24244).empty())
                page(21044, 24244);
            // The parents react to both sisters at the victory celebration.
            range(23790, 23796, 27340);
            more(23796, 27347);
            range(23799, 23800, 27350);
            more(23800, 27352);
            range(23801, 23803, 27353);
            range(8135, 8143, 40132);
            page(8144, 40142);
            page(8145, 40143);
            more(8145, 40226);
            range(8146, 8155, 40144);
            range(8162, 8178, 40165);
            range(8181, 8188, 40185);
            range(8190, 8193, 40194);
        } else if (area == "mhm1f2" && journey) {
            // Daytime farewell from Nera upstairs. Her sister's
            // overnight conversation uses a separate script.
            if (!nextGeneration) {
                p.code = program(m, 0x3560, 1513, 0xffdf5903, 0xd8b7b99a);
                if (!p.code)
                    return false;
                Event present(1396);
                present.op(22);
                present.byte(0);
                present.op(2);
                p.script(present, 1401);
                range(7858, 7860, 40200);
            }
            page(20948, 24335);
            range(21102, 21103, 24394);
            page(21105, 24397);
            page(21107, 24399);
            range(8197, 8198, 40204);
            page(8200, 40207);
            page(8202, 40209);
        } else {
            range(8157, 8159, 40156);
        }
        if (journey && area != "world")
            used += replies(p, bank, area, text);
        if (!used)
            return true;
        std::vector<uint8_t> buffer;
        if (!p.fit || !bank.encode(buffer))
            return false;
        for (auto &[at, bytes] : p.writes)
            std::memcpy(ram + at, bytes.data(), bytes.size());
        SceneBank::commit(ram, buffer);
        std::fprintf(stderr, "[party] Family scene %.*s, %u pages, %zu event edits\n", int(area.size()),
                     area.data(), used, p.writes.size());
        return true;
    }
};
} // namespace bianca::detail
