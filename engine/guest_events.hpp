#pragma once
#include "guest_actor.hpp"
#include "companion_growth.hpp"
#include <map>
#include <vector>

namespace bianca::detail {
// Assemble new events in the field interpreter's own vocabulary. Offsets here
// are relative to the verified room program, never host memory addresses.
struct GuestScene {
    std::vector<uint8_t> bytes;
    unsigned origin;
    explicit GuestScene(unsigned pc) : origin(pc) {}
    unsigned pc() const { return origin + unsigned(bytes.size()); }
    void byte(unsigned x) { bytes.push_back(uint8_t(x)); }
    void op(unsigned x) {
        byte(x);
        byte(x >> 8);
    }
    void value(unsigned x) {
        op(x);
        op(x >> 16);
    }
    void number(float x) { value(std::bit_cast<uint32_t>(x)); }
    void wait(unsigned ticks) {
        op(1);
        op(ticks);
    }
    void flag(unsigned bank, unsigned id, bool on = true) {
        op(on ? 9 : 10);
        byte(bank);
        op(id);
    }
    void jump(unsigned address) {
        op(4);
        value(address);
    }
    void test(unsigned id, unsigned address) {
        op(6);
        byte(2);
        op(id);
        value(address);
    }
    void say(unsigned message) {
        op(33);
        value(message);
    }
    void finish() { op(35); }
    void end() {
        op(0);
        op(0);
    }
    void question(unsigned target) {
        op(34);
        value(target);
    }
    void turn(unsigned id, float angle) {
        op(48);
        op(id);
        number(angle);
        op(156);
        op(id);
    }
    void pace(unsigned id, float speed) {
        op(51);
        op(id);
        number(speed);
    }
    void walk(unsigned id, float x, float z, float y = 0, bool deck = false) {
        op(deck ? 44 : 45);
        op(id);
        number(x);
        number(y);
        number(z);
        if (deck)
            number(0);
    }
    void reached(unsigned id) {
        op(155);
        op(id);
    }
    void leave(unsigned id) {
        op(56);
        op(id);
    }
    void camera(unsigned ticks, float x, float y, float z, float target) {
        op(111);
        op(ticks);
        number(x);
        number(y);
        number(z);
        number(target);
        number(10);
        number(50);
        byte(1);
    }
};

struct GuestEvents {
    static constexpr unsigned home = 0x84d950, table = GuestActor::registry, player = 0x7b7b00;
    static constexpr unsigned offer = 2014, split = 2192, engaged = 2240, limit = 2824;
    static constexpr unsigned adult = 23, child = 32;
    static constexpr unsigned hall = 0x316d686d, ship = 0x756f6173;
    // Choreography can hide a follower and animate an independent resident
    // that shares its texture. A palette identifies a costume, not a pose.
    // Only substitute a unique, visible instance of that costume.
    static unsigned drawNode(Memory m, unsigned model, unsigned joints, uint32_t palette) {
        const unsigned count = m.word(0x7fb7b8);
        if (count > 256)
            return 0;
        unsigned selected = 0;
        for (unsigned i = 0; i < count; ++i) {
            const auto actor = player + 992 * i;
            if (m.word(actor + 288) != model)
                continue;
            const auto slot = m.word(actor + 296), node = m.word(actor - 640);
            if (slot >= 32 || node != 0x9363a0 + 656 * slot || !(m.half(node - 10) & 2) ||
                m.half(node + 464) != joints)
                continue;
            // An actor may stay attached and tick while fully faded.
            if (m.read<float>(node + 496) == 1.f && m.read<float>(node + 500) == 0.f)
                continue;
            const auto material = m.word(node + 436), bone = m.word(node + 440);
            if (material < 0x480000 || material > 0x1ffffa0 || bone < 0x480000 || bone > 0x1ffb000)
                continue;
            const auto page = m.word(material + 84);
            if ((page < 0x480000 && page != GuestActor::siblingPage) || page > 0x1ffba00 ||
                m.word(page) != 0x43505854 || companionHash(m.bytes.subspan(page + 0x41c0, 1024)) != palette)
                continue;
            if (selected && selected != node)
                return 0;
            selected = node;
        }
        return selected;
    }
    using Pages = std::map<unsigned, std::string>;
    struct Plan {
        Memory m;
        unsigned code, archive;
        std::map<unsigned, unsigned> keys;
        GuestActor::Changes writes;
        bool fit = true;
        void put(unsigned at, const std::vector<uint8_t> &bytes) {
            if (at < 0x480000 || at >= m.bytes.size() || bytes.size() > m.bytes.size() - at)
                fit = false;
            else
                writes.emplace_back(at, bytes);
        }
        void script(GuestScene s, unsigned boundary) {
            // Keep the linear decoder synchronized even after a terminal
            // branch. All subsequent object entry points stay addressable.
            if (s.pc() > boundary || boundary - s.pc() == 1) {
                fit = false;
                return;
            }
            while (s.pc() < boundary) {
                if (boundary - s.pc() == 3) {
                    s.op(118);
                    s.byte(0);
                } else
                    s.op(0);
            }
            put(code + s.origin, s.bytes);
        }
        // The current performance owns only the welcome and decision scene.
        // Reuse text space belonging to *inactive* chapters of this room.
        // Keep native lookup keys, windows, wait conditions and input handling.
        bool dialogue(const Pages &lines, bool boat) {
            if (archive < 0x480000 || archive > m.bytes.size() - 0x10000 || m.word(archive) != 0x4144534d ||
                m.word(archive + 12) != archive + 16)
                return false;
            unsigned count = m.word(archive + 8);
            if (count < 20 || count > 1024)
                return false;
            unsigned first = boat ? 0 : 1;
            unsigned begin = m.word(archive + 24 + 12 * first);
            if (begin < archive + 16 + count * 12 || begin > archive + 0xf000)
                return false;
            unsigned used = 0;
            for (const auto &[id, text] : lines) {
                if (text.empty() || text.size() > 768)
                    return false;
                used += unsigned(text.size()) + 2;
            }
            unsigned last = first;
            while (last < count && m.word(archive + 16 + 12 * last) < (boat ? 77u : 7000u)) {
                ++last;
                if (last >= count)
                    return false;
                if (last - first >= lines.size() &&
                    m.word(archive + 24 + 12 * last) >= begin + used + 2 * (last - first - lines.size()))
                    break;
            }
            if (last >= count || last - first < lines.size())
                return false;
            unsigned end = m.word(archive + 24 + 12 * last);
            if (end > archive + 0x10000 || end < begin + used + 2 * (last - first - lines.size()))
                return false;
            // The engine scans past a string for a second NUL. Rebuild all
            // offsets in the reserved range, including empty entries.
            std::vector<uint8_t> contents(end - begin);
            auto it = lines.begin();
            unsigned offset = 0;
            for (unsigned i = first; i < last; ++i) {
                unsigned row = archive + 16 + 12 * i;
                GuestScene entry(0);
                entry.op(0x101);
                entry.op(m.half(row + 6));
                entry.value(begin + offset);
                put(row + 4, entry.bytes);
                if (it != lines.end()) {
                    keys.emplace(it->first, m.word(row));
                    auto &line = it++->second;
                    std::memcpy(contents.data() + offset, line.data(), line.size());
                    offset += unsigned(line.size());
                }
                offset += 2;
            }
            put(begin, contents);
            return fit;
        }
        void speak(GuestScene &s, unsigned key) {
            if (keys.contains(key))
                s.say(keys.at(key));
        }
    };
    static void crossing(Plan &plan) {
        // Boarding takes place after the captain greets the party, before
        // the younger child's existing assisted crossing.
        GuestScene arrival(293), way(406), pass(543), aside(670);
        GuestScene start(1674), apology(2007), family(2071);
        start.jump(arrival.origin);
        plan.script(start, 1682);
        arrival.pace(child, 1.6f);
        arrival.walk(child, -675, -265, -30, true);
        arrival.walk(child, -615, -265, 1, true);
        arrival.reached(child);
        speakAndWait(plan, arrival, 261);
        arrival.jump(way.origin);
        plan.script(arrival, way.origin);
        way.pace(18, 1.2f);
        way.walk(18, -600, -285, .1f, true);
        way.reached(18);
        // Step over the raised sill like the other passengers. Turn along
        // the rail first, then cross the deck beyond the receiving party.
        way.walk(child, -610, -265, 10, true);
        way.walk(child, -601, -265, .1f, true);
        way.walk(child, -601, -236, .1f, true);
        way.walk(child, -558, -232, .1f, true);
        way.reached(child);
        way.jump(pass.origin);
        plan.script(way, pass.origin);
        pass.walk(18, -599, -265, .1f, true);
        pass.reached(18);
        pass.walk(child, -535, -215, .1f, true);
        pass.walk(child, -510, -202, .1f, true);
        pass.pace(17, 1.2f);
        pass.jump(1682);
        plan.script(pass, aside.origin);
        plan.speak(apology, 184);
        plan.script(apology, 2013);
        family.jump(aside.origin);
        plan.script(family, 2077);
        aside.leave(child);
        plan.speak(aside, 187);
        plan.speak(aside, 264);
        aside.jump(2077);
        plan.script(aside, 812);
    }
    static void speakAndWait(Plan &p, GuestScene &s, unsigned id) {
        p.speak(s, id);
        s.finish();
    }
    static void reception(Plan &p) {
        // A vacant resident's independent Talk channel, plus a separate
        // scene branch. Neither of the two original Talk entries is edited.
        GuestScene intro(620), hook(8878);
        hook.jump(intro.origin);
        p.script(hook, 8884);
        intro.say(7284);
        intro.finish();
        if (p.keys.contains(11426))
            speakAndWait(p, intro, 11426);
        intro.pace(adult, 1.15f);
        intro.walk(adult, -108, 63);
        intro.reached(adult);
        intro.turn(adult, 315);
        for (unsigned id : {11428, 11429, 11430, 11432, 11434, 11435, 11436, 11438, 11439})
            if (p.keys.contains(id))
                speakAndWait(p, intro, id);
        intro.jump(8884);
        p.script(intro, 780);
        // If another bride is chosen she walks out of the shot. Neither
        // sister's original scene has to know about the additional resident.
        GuestScene exit(780);
        for (unsigned id : {11461u, 11462u})
            if (p.keys.contains(id))
                speakAndWait(p, exit, id);
        exit.pace(adult, 1.5f);
        exit.walk(adult, -108, 130);
        exit.reached(adult);
        exit.leave(adult);
        exit.test(15, 9824);
        exit.jump(8982);
        // The father comments on the decision to marry Bianca only.
        // Preserve both native flags and the wedding preparations.
        if (p.keys.contains(11496) && p.keys.contains(11497) && p.keys.contains(11498)) {
            GuestScene family(9184);
            family.jump(exit.pc());
            p.script(family, 9190);
            exit.say(7307);
            for (unsigned id : {11496u, 11497u, 11498u})
                p.speak(exit, id);
            exit.jump(9190);
        }
        p.script(exit, 892);
        GuestScene talk(offer);
        talk.op(21);
        talk.byte(2);
        talk.op(12);
        talk.flag(2, 12);
        talk.op(75);
        talk.op(100);
        p.speak(talk, 11442);
        p.speak(talk, 11443);
        talk.question(2140);
        talk.jump(2120);
        GuestScene no(2120), sure(2140);
        p.speak(no, 11458);
        p.speak(no, 11459);
        no.jump(2172);
        p.speak(sure, 11444);
        p.speak(sure, 11446);
        sure.question(2090);
        sure.jump(2166);
        GuestScene reconsider(2166), dismiss(2172);
        p.speak(reconsider, p.keys.contains(11456) ? 11456 : 11458);
        dismiss.finish();
        dismiss.op(101);
        dismiss.op(1);
        dismiss.op(76);
        dismiss.flag(2, 12, false);
        dismiss.end();
        GuestScene yes(2090);
        yes.finish();
        yes.flag(2, 14);
        yes.end();
        p.script(talk, 2090);
        p.script(yes, 2120);
        p.script(no, 2140);
        p.script(sure, 2166);
        p.script(reconsider, 2172);
        p.script(dismiss, split);
        // Native coordinator sets shared progress and the return destination.
        // Only its two original proposals set local 15 or 16.
        GuestScene route(8973), decide(split);
        route.jump(split);
        p.script(route, 8982);
        decide.test(15, exit.origin);
        decide.test(16, exit.origin);
        decide.jump(engaged);
        p.script(decide, engaged);
        GuestScene ceremony(engaged);
        ceremony.flag(2, 12);
        ceremony.op(86);
        ceremony.op(82);
        ceremony.camera(32, -80, 98, -52, -80);
        ceremony.pace(0x8000, .5f);
        ceremony.op(63);
        ceremony.byte(2);
        ceremony.op(0x8000);
        ceremony.number(0);
        ceremony.number(0);
        ceremony.number(49);
        ceremony.number(0);
        ceremony.op(63);
        ceremony.byte(0);
        ceremony.op(0x8000);
        ceremony.number(-97);
        ceremony.number(0);
        ceremony.number(49);
        ceremony.number(0);
        ceremony.turn(adult, 315);
        ceremony.wait(32);
        ceremony.flag(0, 634);
        ceremony.turn(0x8000, 135);
        ceremony.turn(18, 180);
        for (unsigned id : {11447, 11449, 11450, 11451, 11453, 11454})
            if (p.keys.contains(id))
                speakAndWait(p, ceremony, id);
        ceremony.camera(32, -70, 145, -90, -70);
        // Step out in procession, with both sisters in the same shot.
        for (unsigned id : {adult, 19u, 20u, 21u}) {
            ceremony.pace(id, 1.4f);
            if (id == adult)
                ceremony.walk(id, -108, 39);
            if (id == 19)
                ceremony.walk(id, -90, 48);
            if (id == 20)
                ceremony.walk(id, -50, 55);
            if (id != 21)
                ceremony.walk(id, 10, id == adult ? 39 : id == 19 ? 48 : 55);
            if (id != 21)
                ceremony.walk(id, 10, -10);
            ceremony.walk(id, 80, -10);
            ceremony.walk(id, 80, -60);
            ceremony.wait(12);
        }
        ceremony.wait(34);
        ceremony.camera(30, -70, 99.2f, -48.5f, -70);
        ceremony.wait(30);
        ceremony.leave(adult);
        ceremony.jump(10533); // common departure and silk veil errand
        p.script(ceremony, limit);
    }
    // Clone the texture in the resident's own material block. Repointing
    // only this instance leaves its sister and the shared model untouched.
    template <class Paint> static bool dress(uint8_t *ram, Memory m, unsigned index, bool boat, Paint paint) {
        auto node = m.word(player - 640 + index * 992);
        if (node < 0x9363a0 || node >= 0x9363a0 + 32 * 656 || (node - 0x9363a0) % 656)
            return false;
        unsigned material = m.word(node + 436), count = m.word(node + 32), rows = m.word(node + 20);
        if (material < 0x480000 || material > m.bytes.size() - 0x4860)
            return false;
        // Cutscene residents and party members can have a short material
        // pointing at a shared texture. Only the added resident has space
        // for a full texture in the material allocation itself.
        bool sibling = !boat && m.word(material - 8) == 0x60u;
        if ((!sibling && m.word(material - 8) != 0x4860u) || !count || count > 128 || rows < 0x480000 ||
            rows > m.bytes.size() - count * 36)
            return false;
        unsigned q = m.word(material + 84), d = sibling ? GuestActor::siblingPage : material + 128;
        if (q == d)
            return true;
        if (q < 0x480000 || q > m.bytes.size() - 0x4600 || (q < d + 0x4600 && d < q + 0x4600) ||
            m.word(q) != 0x43505854 || m.word(q + 16) != q + 128 + 0x20000000 ||
            companionHash({ram + q + 0x41c0, 1024}) != (boat ? 0xb264e7c7u : 0x045f10adu))
            return false;
        if (sibling &&
            !(m.word(d) == 0x43505854 && m.word(d + 16) == d + 128 + 0x20000000 &&
              companionHash({ram + d + 0x41c0, 1024}) == 0xec22502cu) &&
            std::any_of(ram + d, ram + d + 0x4600, [](uint8_t x) { return x != 0; }))
            return false;
        auto pal = paint(boat, {ram + q + 0x41c0, 1024});
        if (pal.size() != 1024)
            return false;
        std::memcpy(ram + d, ram + q, 0x4600);
        auto put = [&](unsigned at, unsigned x) { std::memcpy(ram + at, &x, 4); };
        for (unsigned off : {16, 240, 244, 248})
            put(d + off, m.word(q + off) + d - q);
        std::memcpy(ram + d + 0x41c0, pal.data(), 1024);
        put(material + 84, d);
        for (unsigned i = 0; i < count; ++i) {
            auto t = rows + i * 36 + 28;
            if (m.word(t) == m.word(q + 16))
                put(t, m.word(d + 16));
        }
        return true;
    }
    static unsigned body(Memory m, bool boat) {
        auto b = m.word(home + 768);
        if (b < 0x480010 || b > m.bytes.size() - 0x10000 || m.word(b - 16) != 0x54534341 ||
            m.word(b - 4) != (boat ? 0x52c0 : 0x6600) || m.word(b + 20) != m.word(0x704d34) ||
            m.word(b + 20) != b + (boat ? 0x1610 : 0x1ad0))
            return 0;
        return b;
    }
    static bool committed(Memory m) {
        auto b = body(m, false);
        if (!b)
            return false;
        unsigned fiber = home + 816 + 25608 + 4 * 72, pc = m.word(fiber + 8);
        return m.bytes[fiber + 5] && m.word(fiber + 12) == 8908 && pc >= engaged && pc < limit &&
               m.half(m.word(b + 20) + 8973) == 4 && m.word(m.word(b + 20) + 8975) == split;
    }
    template <class Text, class Paint>
    static void stage(uint8_t *ram, bool boat, bool eligible, Text text, Paint paint) {
        Memory m{{ram, 0x2000000}};
        unsigned b = body(m, boat);
        if (!b || m.word(0x7b7840) != (boat ? ship : hall))
            return;
        unsigned n = m.word(table + 17256), actors = m.word(0x7fb7b8);
        if (n > 64 || actors > 256)
            return;
        unsigned key = boat ? child : adult, model = boat ? 86 : 74;
        for (unsigned i = 0; i < n; ++i) {
            unsigned row = table + i * 192;
            if (m.word(row + 144) != key)
                continue;
            auto index = m.word(row + 184);
            if (m.word(row + 148) == model && index < actors && m.word(player + index * 992 + 288) == model)
                dress(ram, m, index, boat, paint);
            return;
        }
        if (!eligible || guest.image || n != (boat ? 12 : 4) || actors != (boat ? 46 : 16))
            return;
        auto code = m.word(b + 20);
        auto track = home + 816 + 25608;
        auto scene = track + 3 * 72;
        auto contact = track + 33 * 72;
        if (boat) {
            if (!ram[contact + 5] || m.word(contact + 12) != 1419 || m.word(contact + 8) < 1475 ||
                m.word(contact + 8) >= 1674)
                return;
            if (m.word(table + 2 * 192 + 144) != 14 || m.word(table + 2 * 192 + 148) != 86 ||
                m.word(table + 3 * 192 + 144) != 15 || m.word(table + 3 * 192 + 148) != 79 ||
                m.word(code + 1674) != 0x110033 || m.word(code + 2009) != 83 || m.word(code + 2073) != 86 ||
                m.read<float>(player + 36 * 992) > -700)
                return;
        } else {
            if (m.half(code + 8973) != 6 || m.word(code + 8978) != 9824 || m.word(code + 8880) != 7284 ||
                m.word(table + 192 + 144) != 19 || m.word(table + 384 + 144) != 20)
                return;
        }
        // Reject a different room revision or an overlapping script mod.
        if (companionHash({ram + code, boat ? 2500u : 10642u}) != (boat ? 0x124a2282u : 0x633aa27au))
            return;
        unsigned definition = b + 288 + 64 * key;
        if (m.half(definition + 6) != 1 || m.word(definition + 56) != (boat ? 0 : 1) ||
            (ram[home + 776 + key / 8] & (1u << (key % 8))))
            return;
        Plan plan{m, code, m.word(0x9a14e4), {}, {}};
        auto lines = text(boat);
        if (lines.empty())
            return;
        if (!plan.dialogue(lines, boat)) {
            // Optional remarks never take space from the proposal itself.
            if (boat || !lines.contains(11496))
                return;
            for (unsigned id : {11496u, 11497u, 11498u})
                lines.erase(id);
            if (!plan.dialogue(lines, boat))
                return;
        }
        if (boat)
            crossing(plan);
        else
            reception(plan);
        if (!plan.fit)
            return;
        std::array<float, 4> pose =
            boat ? std::array<float, 4>{-721, -30, -265, 0} : std::array<float, 4>{-108, 0, 63, 0};
        if (!boat && ram[scene + 5] && m.word(scene + 12) == 8491 && m.word(scene + 8) <= 8878)
            pose[2] = 127;
        GuestScene descriptor(0);
        descriptor.value(model);
        descriptor.op(model);
        descriptor.op(1);
        for (unsigned i = 0; i < 3; i++)
            descriptor.number(pose[i]);
        plan.put(definition, descriptor.bytes);
        auto mask = home + 776 + key / 8;
        plan.put(mask, {uint8_t(ram[mask] | (1u << (key % 8)))});
        if (!plan.fit)
            return;
        guest = {b, n, actors, model, key, 0, pose, std::move(plan.writes)};
        std::fprintf(stderr, "[party] Debora %s, resident %u, %zu pages\n", boat ? "boarding" : "reception",
                     key, lines.size());
    }
};
} // namespace bianca::detail
