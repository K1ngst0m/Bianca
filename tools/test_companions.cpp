// c++ -std=c++20 -I.local/run/native/runtime/include tools/test_companions.cpp -o test_companions
// All fixtures are synthetic. No disc, cartridge, card or graphics device needed.
#include "../pc/companion_game.hpp"
#include <cassert>
#include <cmath>
#include <sstream>

using namespace companions;

static void milestoneOn(Story &s, Milestone id) {
    unsigned i = unsigned(id);
    s.banks[i / 8] |= 1 << (i % 8);
}

// The Korean cartridge text uses the cells and particle codes of the PS2 patch.
static void koreanText() {
    Library lib;
    lib.korean = true;
    lib.glyphs.resize(16);
    auto letters = [&](std::u32string_view text) {
        Text out;
        for (char32_t c : text) {
            if (c < 16) {
                out.push_back(uint16_t(c));
                continue;
            }
            auto [it, fresh] = lib.unicode.try_emplace(c, uint16_t(lib.glyphs.size()));
            if (fresh) {
                Glyph g{};
                g.code = c;
                g.advance = 40;
                g.sjis = uint16_t(c < 127 ? c : 0x889f + lib.glyphs.size());
                lib.glyphs.push_back(g);
            }
            out.push_back(it->second);
        }
        return out;
    };
    // Topic: vowel, consonant and a direction after a final L.
    const auto topic = U"\1\x08\ub294\x09\uc740\x0a!", road = U"\1\x08\ub85c\x09\uc73c\ub85c\x0a";
    auto said = [&](std::u32string_view name, std::u32string_view line) {
        companions::Group group(lib, {}, {}, {}, false);
        group.names[1] = letters(name);
        companions::Page p{{}, letters(line)};
        assert(group.fill(p, 0));
        return p.line;
    };
    assert(said(U"\ub9ac\ub3c4", topic) == letters(U"\ub9ac\ub3c4\ub294!"));
    assert(said(U"\ub808\uc628", topic) == letters(U"\ub808\uc628\uc740!"));
    assert(said(U"\uc544\ubca8", topic) == letters(U"\uc544\ubca8\uc740!"));
    assert(said(U"\ub808\uc628", road) == letters(U"\ub808\uc628\uc73c\ub85c"));
    assert(said(U"\uc544\ubca8", road) == letters(U"\uc544\ubca8\ub85c"));
    assert(korean::balanced(letters(topic)) && !korean::balanced(letters(U"\x08\ub294\x09\uc740")) &&
           !korean::balanced(letters(U"\x09\uc740\x0a")));

    auto cells = [&](std::u32string_view text) {
        std::string out;
        for (auto g : letters(text)) {
            const auto cell = lib.glyphs[g].sjis;
            if (cell > 255)
                out += char(cell >> 8);
            out += char(cell);
        }
        return out;
    };
    FamilyText text{lib, false};
    auto line = [&](std::u32string_view name, std::u32string_view body) {
        lib.pages[1] = {letters(name), letters(body)};
        return text(1);
    };
    const std::string hero = "@\x8e\xe5@", space = "\x83\x7e";
    assert(line(U"\ub9ac", topic) == "@\x8f\x97@" + cells(U"\ub9ac") + "\x81\x75" + hero + "\xea\x80!");
    assert(line(U"\uc0b0\ucd08", U"\uac00 \ub098\u2026").starts_with("@\x92\x6a@"));
    assert(line(U"", U"\uac00 \ub098\u2026") == cells(U"\uac00") + space + cells(U"\ub098") + "\x81\x63");
    assert(line(U"", U"\2\x08\uace0\x09\uc774\uace0\x0a") == "@\x8e\x71@\xea\x86" + cells(U"\uace0"));
    assert(line(U"", road) == hero + "\xea\x85" + cells(U"\ub85c"));
    assert(line(U"", U"\1\x08\uc600\x09\uc774\uc5c8\x0a\ub2e4") == hero + "\xea\x86\xea\x88" + cells(U"\ub2e4"));
    // Battle rows drop the voice mark and use the one-byte space. A trail byte is no space.
    lib.pages[2] = {letters(U"\uc790\ubbf8"), letters(U"\1\x08\uc57c\x09\uc544\x0a, \uac00 \ub098\u2026")};
    assert(text.battle(2) == cells(U"\uc790\ubbf8") + "\x81\x75@W1@\xea\x84,\x7f" + cells(U"\uac00") + "\x7f" +
                                 cells(U"\ub098") + "\x81\x63");
    assert(companions::korean::battleLine("\x81\x83\x7e\x83\x7e") == "\x81\x83~\x7f");
    // Words wrap before 20 cells. Rows below a speaker keep their indent.
    std::u32string words;
    for (int i = 0; i < 9; ++i)
        words += U"\uac00\ub098\ub2e4 ";
    words.pop_back();
    auto wrapped = line(U"\ub9ac", words);
    assert(wrapped.find("\n\x81\x40\x81\x40") != wrapped.npos && wrapped.find(space + "\n") == wrapped.npos);
    wrapped = line(U"", words);
    assert(wrapped.find('\n') != wrapped.npos && wrapped.find("\x81\x40") == wrapped.npos);
    // Cartridge text never becomes a command. Unresolved names keep the disc text.
    assert(line(U"", U"@%[]") == "????" && line(U"", U"\6").empty());

    // Debora's fixed name follows the language, player-entered names stay.
    using bianca::detail::GuestActor;
    std::vector<uint8_t> ram(0x2000000);
    auto *label = ram.data() + GuestActor::record + 58;
    std::memcpy(label, GuestActor::name.data(), GuestActor::name.size());
    for (auto [language, name] : {std::pair<std::string_view, std::string_view>{"ko", GuestActor::hangul},
                                  {"en", GuestActor::latin}, {"ko", GuestActor::hangul}, {"ja", GuestActor::name}}) {
        GuestActor::localize(ram.data(), language);
        assert(!std::memcmp(label, name.data(), name.size()) && !label[name.size()]);
    }
    std::memcpy(label, "Deb", 4);
    GuestActor::localize(ram.data(), "ko");
    assert(!std::memcmp(label, "Deb", 4));
}

static void conversationTopics() {
    using namespace bianca::detail;
    std::vector<uint8_t> ram(0x2000000), bytes;
    Memory m{ram};
    SceneBank bank{m, 0x480000, {}};
    assert(bank.set(410, "first", 120));
    assert(bank.append(410, "second", 125));
    assert(bank.set(411, "ambient"));
    assert(bank.set(412, "reply", 500010));
    assert(bank.encode(bytes));
    assert(!SceneBank::prompt(m, 410, 0));
    SceneBank::commit(ram.data(), bytes);
    assert(SceneBank::prompt(m, 410, 0) == 120);
    assert(SceneBank::prompt(m, 410, 1) == 125);
    assert(!SceneBank::prompt(m, 410, 2));
    assert(!SceneBank::prompt(m, 411, 0));
    assert(!SceneBank::prompt(m, 412, 0));
    // Earlier checkpoints and truncated indexes use the original room link.
    ram[SceneBank::start + 12] = 1;
    assert(!SceneBank::prompt(m, 410, 0));
    std::memset(&ram[SceneBank::start + 12], 0, 4);
    assert(!SceneBank::prompt(m, 410, 1));
}

static void neighborhood() {
    using namespace bianca::detail;
    std::vector<uint8_t> ram(0x2000000), bytes;
    Memory m{ram};
    constexpr unsigned origin = 0x490000;
    constexpr char first[] = "a\0b\0";
    std::memcpy(ram.data() + origin, first, sizeof(first));
    SceneBank bank{m, 0x480000, {}};
    bank.rows.emplace(6247, SceneBank::Row{0xcccc0102, origin, {}});
    bank.rows.emplace(6538, SceneBank::Row{0xcccc0101, origin, {}});
    bank.rows.emplace(6246, SceneBank::Row{0xcccc0101, origin, {}});
    auto text = [](unsigned n) { return std::to_string(n); };
    assert(!Household::neighbors(bank, "unknown", text));
    assert(Household::neighbors(bank, "mhm1f2", text));
    assert(bank.rows.at(6247).flags == 0xcccc0104);
    assert(bank.rows.at(6246).offset == origin);
    assert(bank.rows.at(6247).text == std::string("a\0b\0"
                                                  "9873\0"
                                                  "9887",
                                                  13));
    assert(bank.encode(bytes));
    SceneBank::commit(ram.data(), bytes);
    assert(!SceneBank::prompt(m, 6247, 1) && SceneBank::prompt(m, 6247, 2) == 9873);
    assert(SceneBank::prompt(m, 6247, 3) == 9887 && SceneBank::prompt(m, 6538, 1) == 10380);
    assert(!std::memcmp(ram.data() + origin, first, sizeof(first)));
    bank.rows.at(6246).offset = unsigned(ram.size() - 1);
    assert(!bank.follow(6246, "unreadable", 0));
}

static void realmChat() {
    std::vector<uint8_t> ram(0x2000000);
    Story story;
    story.stamp.generation = 1;
    milestoneOn(story, Milestone::secondGeneration);
    milestoneOn(story, Milestone::floraRoute);
    View v;
    v.map = "town"; // The last doorway isn't the terrain.
    v.scene = Scene::world;
    Supplies team;
    team.active = 3;
    team.party.resize(3);
    team.party[0].character = 6;
    team.party[1].character = 7;
    team.party[2].character = 5;
    for (auto &p : team.party)
        p.stats.hp = 1;
    Library lib;
    auto topic = [&](const char *map, unsigned actor, uint16_t id) {
        Rule r{};
        std::strcpy(r.map, map);
        r.actor = actor;
        r.era = 2;
        r.key = r.message = id;
        lib.topicStarts.insert(id);
        lib.pages.emplace(id, companions::Page{{}, {id}});
        lib.rules.push_back(r);
    };
    topic("world", 13, 20);
    topic("ocean", 13, 21); // Legacy import of the second fairy visit.
    topic("fairy", 14, 22);
    topic("dark", 13, 31);
    topic("dark", 14, 32);
    topic("dark", 13, 33);
    topic("dark", 14, 34);
    topic("dark", 7, 35);
    auto old = lib.rules.front();
    old.era = 0;
    old.actor = 3;
    assert(old.area() == "fairy");
    companions::Group group(lib, v, team, story, true);
    auto visit = [&](uint8_t layer, std::initializer_list<uint16_t> expected) {
        ram[0x818b70] = layer;
        auto realm = bianca::detail::worldRealm({ram});
        Director state;
        for (auto line : expected) {
            state.chat(lib, v, story, group, realm);
            assert(bool(ready) == bool(line));
            if (line)
                assert(next.page.line == Text{line});
            ready = false;
        }
    };
    visit(0, {20});
    visit(1, {21, 22});
    visit(3, {21, 22});
    visit(2, {31, 32, 35, 33, 34});
    // Opening or cancelling must not spend a response. Selections
    // from a previous menu (including across a load) must be ignored.
    Director d;
    auto choose = [&] {
        companions::Group g(lib, v, team, story, true);
        d.offers(lib, v, story, team, g, Realm::dark);
        return d.pending.token << 8;
    };
    team.active = 1;
    team.reserveAccessible = false;
    auto oldPick = choose();
    assert(d.pending.rows.size() == 3 && !d.pending.rows[0].reserve);
    assert(d.pending.rows[1].reserve && !d.pending.rows[1].accessible && !d.pending.rows[1].message);
    team.reserveAccessible = true;
    team.party[2].stats.hp = 0;
    auto current = choose();
    assert(d.pending.rows[1].message == 32 && d.pending.rows[1].accessible);
    assert(!d.pending.rows[2].alive && !d.pending.rows[2].message);
    d.accept(oldPick | 1);
    assert(d.uses.empty());
    d.accept(current | 1);
    d.accept(current | 1);
    assert(d.uses.size() == 1 && d.uses.at(32) == 1 && d.spoken[14]);
    team.party.pop_back();
    team.party[1].character = 5;
    companions::Group nera(lib,v,team,story,false);
    d.offers(lib,v,story,team,nera,Realm::dark);
    assert(d.pending.rows.size() == 2 && d.pending.rows[1].actor == 6 && !d.pending.rows[1].message);
    assert(nera.speaker(1) == 1 && nera.speaker(0) == 0 && group.speaker(5) == 7);
    d.accept((d.pending.token << 8) | 1);
    assert(d.uses.size() == 1);
    team.active = 0;
    team.party.clear();
    choose();
    assert(d.pending.rows.empty());
    visit(255, {0});
}

static void family() {
    Story story;
    story.stamp.generation = 1;
    milestoneOn(story, Milestone::secondGeneration);
    milestoneOn(story, Milestone::floraRoute);
    assert(milestone(story, 504, true) == false);
    milestoneOn(story, Milestone::reinhartChildrenReunited);
    assert(milestone(story, 504, true) == true);
    View v;
    v.map = "town";
    v.scene = Scene::field;
    Supplies team;
    team.party.resize(2);
    team.party[0].character = 6;
    team.party[1].character = 5;
    for (auto &p : team.party)
        p.stats.hp = 1;
    team.active = 1; // Only the son is present.
    Library lib;
    lib.unicode['?'] = 16;
    lib.unicode['.'] = 17;
    lib.speakers[6] = {30};
    lib.speakers[7] = {31};
    Story childhoodFriend;
    milestoneOn(childhoodFriend, Milestone::biancaRoute);
    companions::Group blond(lib, v, team, childhoodFriend, false);
    assert(blond.face(9, 2) == 12);
    assert(blond.face(13, 2) == 13 && blond.face(14, 2) == 16);
    assert(blond.face(16, 0) == 19 && blond.face(17, 1) == 20);
    assert(blond.face(18, 2) == 21 && blond.face(19, 2) == 22);
    auto topic = [&](unsigned id, unsigned gate, unsigned trigger = 0) {
        Rule r{};
        std::strcpy(r.map, "town");
        r.actor = 13;
        r.era = 2;
        r.key = r.message = id;
        r.trigger = trigger;
        r.check = 1;
        r.a = gate;
        lib.pages.emplace(id, companions::Page{{}, {uint16_t(id)}});
        lib.rules.push_back(r);
    };
    topic(20, 236);
    topic(21, 601);
    topic(22, 601, 32);
    topic(23, 65535);
    topic(24, 601, 45);
    lib.rules.back().period = 4;
    v.clock = Clock{387, Clock::Phase::day, true, true};
    for (bool debora : {false, true}) {
        companions::Group son(lib, v, team, story, debora);
        assert(!son.present[6] && !son.present[7]);
        companions::Page reference{{}, {5}};
        assert(son.fill(reference, 13) && reference.line[0] == (debora ? 31 : 30));
        Director state;
        auto show = [&](unsigned expected) {
            state.chat(lib, v, story, son);
            assert(ready && next.icon == (debora ? 15 : 14));
            assert(son.face(14, 2) == (debora ? 18 : 17));
            assert(next.page.line == Text{uint16_t(expected)});
            ready = false;
        };
        state.trigger = 32;
        show(debora ? 22 : 20);
        show(debora ? 21 : 20);
        state.trigger = 0;
        show(debora ? 21 : 20);
        state.trigger = 45;
        show(debora ? 21 : 20);
        v.clock = Clock{1380, Clock::Phase::night, false, true};
        show(debora ? 24 : 20);
        v.clock = Clock{387, Clock::Phase::day, true, true};
        team.active = 2;
        companions::Group together(lib, v, team, story, debora);
        assert(together.present[7] == debora && together.present[6] != debora);
        team.party[1].stats.hp = 0;
        companions::Group fallen(lib, v, team, story, debora);
        assert(!fallen.present[6] && !fallen.present[7]);
        team.party[1].stats.hp = 1;
        team.active = 1;
    }
}

static void proposal() {
    using Adapter = bianca::detail::BrideAdapter;
    Story story;
    story.stamp.generation = 1;
    Field f;
    f.count = 2;
    for (auto &a : f.cast) {
        a.attached = true;
        a.role = Role::resident;
        a.actor.pose.valid = true;
        a.actor.pose.xyz[2] = 63;
    }
    f.cast[0].actor.model = 67;
    f.cast[0].actor.pose.xyz[0] = -50;
    f.cast[1].actor.model = 74;
    f.cast[1].actor.pose.xyz[0] = -90;
    assert(!Adapter::atChoice(story, f));
    milestoneOn(story, Milestone::waterRing);
    assert(Adapter::atChoice(story, f));
    f.cast[0].attached = false;
    assert(!Adapter::atChoice(story, f));
    f.cast[0].attached = true;
    milestoneOn(story, Milestone::spouseChosen);
    assert(!Adapter::atChoice(story, f));

    Adapter actor;
    std::vector<uint8_t> ram(Adapter::size);
    assert(!actor.chosen(ram.data()));
    assert(costume(false, {}).empty());
    std::array<uint8_t, 1024> colors;
    colors.fill(180);
    auto paint = costume(false, colors);
    assert(paint.size() == colors.size());
    for (unsigned i = 3; i < colors.size(); i += 4)
        assert(uint8_t(paint[i]) == colors[i]);
    actor.edit(ram.data(), 0x480000, paint);
    assert(ram[0x480003] == 180);
    actor.undo(ram.data());
    assert(!ram[0x480003]);
    actor.edit(ram.data(), 0x480000, paint);
    ram[0x480003] = 3; // Memory now belongs to the next map.
    actor.undo(ram.data());
    assert(ram[0x480003] == 3);

    // A family gate alone must never turn an existing marriage into a new one.
    milestoneOn(story, Milestone::floraChosen);
    assert(story.route() == Route::flora);
    auto r = ram.data() + Adapter::record;
    r[54] = r[56] = 5;
    std::memcpy(r + 58, Adapter::name.data(), Adapter::name.size());
    story.elderDaughter = actor.chosen(ram.data());
    assert(story.route() == Route::debora && story.spouse() == Route::undecided);
    milestoneOn(story, Milestone::floraRoute);
    assert(milestone(story, 504, true) == false);
    milestoneOn(story, Milestone::reinhartChildrenReunited);
    assert(milestone(story, 504, true) == true);
    assert(story.spouse() == Route::debora);
    using Guest = bianca::detail::GuestActor;
    Guest::localize(ram.data(), "en");
    assert(actor.chosen(ram.data()) && !std::memcmp(r + 58, "Debora", 7));
    r[64] = 'h';
    Guest::localize(ram.data(), "ja");
    assert(!actor.chosen(ram.data()) && !std::memcmp(r + 58, "Deborah", 7));
    r[64] = 0;
    Guest::localize(ram.data(), "ja");
    assert(actor.chosen(ram.data()) && !std::memcmp(r + 58, Guest::name.data(), Guest::name.size()));
    r[56] = 4;
    assert(!actor.chosen(ram.data()));
}

static void guestDialogue() {
    using namespace companions::story;
    const std::string voice = "@\x8f\x97@";
    const auto named = guestLine("[" + voice + "Guest: One two three four five six seven eight nine.");
    assert(named.starts_with(voice + "Guest: ") && named.find('\n') != std::string::npos);
    assert(named.ends_with("\x81\x44"));
    const auto anonymous = guestLine(voice + "\x81\x96" "Here!");
    assert(anonymous == voice + "\x81\x96" "Here\x81\x49");
    assert(guestLine(voice + "Hello @\x8e\xe5@").ends_with("@\x8e\xe5@"));
}

static void household() {
    using namespace bianca::detail;
    std::vector<uint8_t> ram(0x2000000);
    Memory memory{ram};
    Story story;
    story.stamp.generation = 1;
    constexpr unsigned code = 0x490000;
    auto check = [&](unsigned page, unsigned question = 0, int member = -1) {
        for (unsigned key : {0u, 4u}) {
            for (bool missing : {false, true}) {
                Member relative{};
                relative.record = uint16_t(member);
                SceneBank bank{memory, 0x510000, {}};
                GuestEvents::Plan plan{memory, code, bank.original, {}, {}};
                Household::conversation(
                    plan, bank, key, story, {&relative, member < 0 ? 0u : 1u}, [&](unsigned id) {
                        return std::string(missing && id == (page == 11417 ? 11418 : page) ? "" : "page");
                    });
                assert(plan.fit != missing);
                if (missing)
                    continue;
                unsigned at = code + (key ? 255 : 0);
                for (const auto &[pos, bytes] : plan.writes) {
                    assert(pos == at);
                    std::memcpy(ram.data() + pos, bytes.data(), bytes.size());
                    at += bytes.size();
                }
                assert(at == code + (key ? 462 : 167));
                unsigned start = plan.writes.front().first;
                assert(memory.half(start + 10) == 33);
                assert(memory.word(start + 12) == FamilyEvents::extra + page);
                auto second = start + Household::follow;
                assert(memory.half(second) == (question ? 33 : 0));
                if (question)
                    assert(memory.word(second + 2) == FamilyEvents::extra + question);
            }
        }
    };
    check(9876, 9880);
    milestoneOn(story, Milestone::fireRing);
    check(10372, 10382);
    check(10376, 0, 2);
    milestoneOn(story, Milestone::waterRing);
    check(11417, 11421);
    milestoneOn(story, Milestone::spouseChosen);
    check(11467);
    milestoneOn(story, Milestone::spouseJoined);
    check(12024);
    milestoneOn(story, Milestone::floraRoute);
    check(12337);
    milestoneOn(story, Milestone::secondGeneration);
    check(24344, 24349, 5);
    check(24339, 24349, 7);
    milestoneOn(story, Milestone::watchtowerVictory);
    check(24339, 24364, 6);
    milestoneOn(story, Milestone::endingJourney);
    check(27384);

    GuestEvents::Plan visit{memory, code, 0, {}, {}};
    FamilyEvents::introduction(visit);
    assert(visit.fit && visit.writes.size() == 3);
    for (const auto &[pos, bytes] : visit.writes)
        std::memcpy(ram.data() + pos, bytes.data(), bytes.size());
    const auto ask = code + memory.word(code + 1439);
    assert(memory.half(ask) == 2 && memory.half(ask + 3) == FamilyEvents::introduced);
    assert(memory.word(ask + 5) == 1443);
    const auto prompt = ask + 15;
    assert(memory.half(prompt) == 34 && memory.word(prompt + 20) == prompt - code);
    const auto yes = code + memory.word(prompt + 2);
    assert(memory.half(yes + 18) == 9 && memory.half(yes + 21) == FamilyEvents::introduced);
    assert(memory.word(yes + 25) == 1443);
}

static void resident(bool boat, bool remarks = false) {
    using Events = bianca::detail::GuestEvents;
    using Actor = bianca::detail::GuestActor;
    std::vector<uint8_t> ram(0x2000000);
    bianca::detail::Memory m{ram};
    auto put = [&](unsigned at, unsigned value) { std::memcpy(ram.data() + at, &value, 4); };
    constexpr unsigned code = 0x490000, archive = 0x500000, total = 40;
    put(archive, 0x4144534d);
    put(bianca::detail::SceneBank::pointer, archive);
    put(archive + 4, 0x10000);
    put(archive + 8, total);
    put(archive + 12, archive + 16);
    for (unsigned i = 0; i < total; ++i) {
        auto row = archive + 16 + 12 * i;
        put(row, (boat ? 9 : 6188) + i);
        put(row + 4, 0x101);
        put(row + 8, archive + 1024 + i * 128);
        ram[archive + 1024 + i * 128] = 's';
    }
    Library lib;
    lib.glyphs.resize(17);
    lib.glyphs[16].sjis = 'a';
    for (unsigned id : {184, 187, 261, 264})
        lib.pages[id].line = {16};
    for (unsigned id = 11426; id <= 11459; ++id)
        lib.pages[id].line = {16};
    auto lines = sceneText(lib, boat, true);
    assert(lines.size() == (boat ? 4 : 23));
    if (remarks)
        for (unsigned id : {11461u, 11462u, 11496u, 11497u, 11498u})
            lines.emplace(id, "extra");
    lib.pages.erase(261);
    assert(sceneText(lib, true, true).empty());
    Events::Plan plan{m, code, archive, {}, {}};
    assert(plan.dialogue(lines));
    if (boat)
        Events::crossing(plan);
    else
        Events::reception(plan);
    assert(plan.fit);
    auto hook = code + (boat ? 1674 : 8878);
    put(Actor::program, code);
    Actor actor{code, 0, 0, 74, boat ? Events::child : Events::adult, 0, {}, std::move(plan.writes)};
    unsigned args[8]{};
    assert(actor.take(m, args) && args[2] == actor.key);
    assert(!actor.take(m, args));
    // Neither a queued request nor a failed construction may redirect execution.
    actor.bound(ram.data());
    assert(!m.word(hook) && m.word(archive + 1024) == 's');
    put(Actor::registry + 17256, 1);
    put(0x7fb7b8, 1);
    put(Actor::registry + 144, actor.key);
    put(Actor::registry + 148, actor.model);
    put(0x7b7880, 0x9363a0);
    actor.bound(ram.data());
    assert(actor.changes.empty() && m.half(hook) == 4 && m.word(hook + 2) == (boat ? 293 : 620));
    using Bank = bianca::detail::SceneBank;
    assert(Bank::installed(m, m.word(Bank::pointer)));
    for (auto [id, key] : plan.keys) {
        assert(key == Bank::extra + id && Bank::prompt(m, key, 0) == id);
        auto row = Bank::header + 16 + 12 * total;
        while (row < Bank::header + 16 + 12 * (total + lines.size()) && m.word(row) < key) row += 12;
        assert(m.word(row) == key);
        bool translated = false;
        assert(bianca::detail::translation::message(ram.data(), row, [&](auto...) {
            translated = true;
            return std::string("unrelated sailor");
        }) == row);
        assert(!translated && m.word(row + 8) < Bank::start + Bank::capacity);
    }
    assert(m.word(archive + 24) == archive + 1024 && m.word(archive + 1024) == 's');
    if (boat) {
        // Both disputed IDs remain ordinary translatable disc rows.
        for (unsigned id : {9u, 43u}) {
            const auto row = Bank::header + 16 + 12 * (id - 9);
            const auto display = bianca::detail::translation::message(
                ram.data(), row, [&](unsigned key, std::string_view source, unsigned, bool) {
                    assert(key == id && source == "s");
                    return std::string("sailor");
                });
            assert(display != row && m.string(m.word(display + 8), 16) == "sailor");
        }
        // Read back the installed walk commands. Crossing the rail needs
        // height, and the entire path must clear both people on deck.
        float x = -615, z = -265;
        unsigned pc = code + 438;
        assert(m.read<float>(pc + 4) == -610 && m.read<float>(pc + 8) >= 10);
        for (; m.half(pc) == 44; pc += 20) {
            assert(m.half(pc + 2) == Events::child);
            float dx = m.read<float>(pc + 4) - x, dz = m.read<float>(pc + 12) - z;
            float length2 = dx * dx + dz * dz;
            assert(length2 > 0);
            for (float person : {-265.f, -252.f}) {
                float t = std::clamp(((-585 - x) * dx + (person - z) * dz) / length2, 0.f, 1.f);
                float a = x + t * dx + 585, b = z + t * dz - person;
                assert(a * a + b * b >= 15 * 15);
            }
            x += dx;
            z += dz;
        }
        assert(m.half(pc) == 155 && x > -570 && z > -240);
    } else {
        assert(m.half(code + Events::offer) == 21);
        assert(m.word(code + 8975) == Events::split);
        assert(m.word(code + Events::split + 20) == Events::engaged);
        assert(!m.word(code + 8982) && !m.word(code + 9824));
        if (remarks) {
            auto pc = m.word(code + 9186);
            assert(m.half(code + 9184) == 4 && pc >= 780 && pc + 30 <= 892);
            assert(m.half(code + pc) == 33 && m.word(code + pc + 2) == 7307);
            for (unsigned id : {11496u, 11497u, 11498u}) {
                pc += 6;
                assert(m.half(code + pc) == 33 && m.word(code + pc + 2) == plan.keys.at(id));
            }
            assert(m.half(code + pc + 6) == 4 && m.word(code + pc + 8) == 9190);
        } else {
            assert(!m.word(code + 9184));
        }
    }
    lines.begin()->second.assign(769, 'x');
    Events::Plan bad{m, code, archive, {}, {}};
    assert(!bad.dialogue(lines) && bad.writes.empty());
}

static void growth() {
    std::array<uint8_t, 3600> levels{};
    for (unsigned i = 1; i <= 99; ++i) {
        unsigned xp = i * (i - 1) / 2;
        std::memcpy(levels.data() + i * 36, &xp, 4);
        for (unsigned j : {12, 14, 4, 6, 32, 8, 10})
            levels[i * 36 + j] = uint8_t(i + j);
    }
    Growth curve;
    assert(curve.load(bianca::detail::Progression::differences(levels)));
    for (unsigned i = 1; i <= 99; ++i)
        assert(curve.threshold(i) == i * (i - 1) / 2);
    auto hp = curve.gain(10, Attribute::hp, 22, 0);
    assert(hp && hp->nominal == 1 && hp->reference == 23);
}

static void wardrobe() {
    using W = bianca::detail::Wardrobe;
    using Actor = bianca::detail::GuestActor;
    std::vector<uint8_t> buf(0x2000000);
    auto ram = buf.data();
    bianca::detail::Memory m{buf};
    auto put = [&](unsigned addr, unsigned n) { std::memcpy(ram + addr, &n, 4); };
    constexpr unsigned base = 0xa00020;
    put(W::pointer, base);
    put(W::pointer - 4, base - 32);
    put(W::pointer + 4, base + W::count * W::stride);
    put(base - 32, 0x52504d49);
    put(Actor::record + 54, 5 + 65536u * 5);
    put(base + W::prototype[0] * W::stride + 72, 44);
    W::fallback(ram);
    assert(m.word(W::pointer) == base);
    std::memcpy(ram + Actor::record + 58, Actor::name.data(), Actor::name.size());
    put(W::stamp + 2, 42);
    W::fallback(ram);
    assert(m.word(W::pointer) == base);
    put(W::stamp + 2, 0);
    W::fallback(ram);
    assert(W::active(m) && W::limit(m) == 264);
    assert(m.word(W::data + W::count * W::stride + 72) == 44);
    assert(m.word(W::data + W::count * W::stride + 64) == 32);
    assert(m.word(base + W::prototype[0] * W::stride + 64) == 0);
    constexpr unsigned goods = 0x6b53f0 + W::sundries * 11, extra = W::shelf + 12;
    put(goods, 10 + (6 << 8) + (2 << 16));
    for (unsigned i = 0; i < 6; ++i) {
        ram[goods + 3 + i] = 20 + i;
        ram[W::shelf + 2 * i] = 20 + i;
    }
    W::stock(ram, W::sundries);
    assert(m.word(extra) == 0); // A card loaded without the cartridge.
    put(W::stamp + 8, 0xb00000);
    W::stock(ram, W::sundries + 1);
    assert(m.word(extra) == 0);
    ++ram[W::shelf];
    W::stock(ram, W::sundries);
    assert(m.word(extra) == 0);
    --ram[W::shelf];
    put(extra, 91);
    W::stock(ram, W::sundries);
    assert(m.word(extra) == 91);
    put(extra, 0);
    W::stock(ram, W::sundries);
    W::stock(ram, W::sundries);
    assert(m.word(extra) == 263 && m.half(W::shelf + 10) == 25 && !m.bytes[goods + 9]);
    {
        constexpr unsigned window = 0x73087c, context = W::shop, qty = context + 4758;
        put(context + 4752, W::shelf);
        put(context + 4680, window);
        put(context + 4756, 2);
        put(window + 2160, 6);
        for (unsigned i = 0; i < 6; ++i)
            ram[qty + 2 * i] = i + 1;
        put(qty + 12, 0x12345678);
        auto select = [&](unsigned row) {
            put(window + 2164, row);
            auto r = W::scroll(ram, context, row);
            assert(m.half(window + 2164) == r && m.word(qty + 12) == 0x12345678);
            return m.half(m.word(context + 4752) + 2 * r);
        };
        for (unsigned i = 0; i < 6; ++i)
            assert(select(i) == 20 + i);
        assert(m.half(qty) == 2 && m.half(qty + 10) == 1);
        assert(select(5) == 263);
        ram[qty + 10] = 9;
        assert(select(0) == 20 && m.half(qty) == 1 && m.half(qty + 10) == 6);
        assert(select(5) == 263 && m.half(qty + 10) == 9);
        for (int i = 4; i >= 0; --i)
            assert(select(i) == 21 + i);
        assert(select(0) == 20 && m.word(context + 4752) == W::shelf);
        put(window + 2160, 1);
        assert(select(5) == 25 && m.word(context + 4752) == W::shelf);
        put(window + 2160, 6);
        put(context + 4756, 5);
        assert(select(5) == 25 && m.word(context + 4752) == W::shelf);
    }
    put(W::stamp + 8, 0);
    unsigned bag = Actor::record + 264;
    put(bag, 58u + (87u << 16));
    put(bag + 4, 120u + (140u << 16));
    put(bag + 8, 147u);
    W::equip(ram);
    assert(m.half(bag) == 260 && m.half(bag + 2) == 262 && m.half(bag + 4) == 140 && m.half(bag + 6) == 147);
    put(Actor::record + 58, 0);
    W::fallback(ram);
    assert(!W::active(m) && m.word(W::pointer) == base && m.half(bag) == 260);
    assert(!W::spell(0) && W::spell(31) == 48 && W::spell(5) == 16);
}

static void sharedCostume() {
    using Events = bianca::detail::GuestEvents;
    std::vector<uint8_t> ram(0x2000000);
    bianca::detail::Memory m{ram};
    auto put = [&](unsigned at, uint32_t x) { std::memcpy(ram.data() + at, &x, sizeof(x)); };
    constexpr unsigned follower = 0x9363a0, dancer = follower + 656;
    constexpr unsigned material = 0x900000, texture = 0x1300000;
    put(0x7fb7b8, 2);
    put(material + 84, texture);
    put(texture, 0x43505854);
    for (unsigned i : {0u, 1u}) {
        unsigned a = Events::player + 992 * i, n = follower + 656 * i;
        put(a - 640, n);
        put(a + 288, 74);
        put(a + 296, i);
        put(n - 10, 2);
        put(n + 436, material);
        put(n + 440, 0x1200000 + i * 0x5000);
        put(n + 464, 39);
        put(n + 500, 0x3f800000);
    }
    auto palette = bianca::detail::companionHash(m.bytes.subspan(texture + 0x41c0, 1024));
    auto draw = [&] { return Events::drawNode(m, 74, 39, palette); };
    assert(!draw());
    put(follower + 496, 0x3f800000);
    put(follower + 500, 0);
    assert(draw() == dancer);
    put(dancer - 10, 0);
    assert(!draw());
    put(follower + 496, 0);
    put(follower + 500, 0x3f800000);
    assert(draw() == follower);
    put(Events::player + 296, 1);
    assert(!draw());
}

static void storyChoice() {
    using namespace bianca::detail;
    std::vector<uint8_t> ram(Adventure::address + 2, 0xff);
    auto *p = ram.data();
    auto &bits = ram[Adventure::address];
    for (unsigned old = 0; old < 256; ++old) {
        for (auto mode : {Adventure::classic, Adventure::remaster, Adventure::debora}) {
            bits = uint8_t(old);
            Adventure::set(p, mode);
            Adventure::set(p, mode);
            assert(Adventure::read(p) == mode);
            assert(GuestActor::needsExpansion(p) == (mode != Adventure::classic));
            assert(((bits ^ old) & ~Adventure::mask) == 0);
            assert(ram[Adventure::address - 1] == 0xff && ram.back() == 0xff);
        }
    }
    auto *person = p + GuestActor::record;
    std::memset(person, 0, 348);
    person[54] = person[56] = 5;
    std::memcpy(person + 58, "Debora", 7);
    for (auto mode : {Adventure::classic, Adventure::remaster}) {
        Adventure::set(p, mode);
        assert(!GuestActor::saved({ram}));
    }
    Adventure::set(p, Adventure::debora);
    std::memcpy(person + 58, "Custom", 7);
    GuestActor::localize(p, "ja");
    assert(GuestActor::saved({ram}) && !std::memcmp(person + 58, "Custom", 7));
    Adventure::set(p, Adventure::unmarked);
    assert(!GuestActor::saved({ram}) && !GuestActor::needsExpansion(p));
    std::memcpy(person + 58, "Debora", 7);
    assert(GuestActor::saved({ram}) && GuestActor::needsExpansion(p));
}

static void reactionKeys() {
    assert(!response("", 0));
    assert(response("", 1) == 101 && response("", 4) == 104);
    assert(!response("", 5));
    assert(response("mhk1", 7822) == 11925);
    assert(!response("mhk2", 7822));
    assert(!response("", ~0u));
}

static void ballroom() {
    using namespace bianca::detail;
    std::vector<uint8_t> ram(0x900000, 0);
    Memory m{ram};
    constexpr unsigned code = 0x490000, bride = 81, hero = 84;
    auto command = [&](unsigned pc, unsigned op, unsigned actor) {
        ram[code + pc] = uint8_t(op);
        ram[code + pc + 1] = uint8_t(op >> 8);
        ram[code + pc + 2] = uint8_t(actor);
    };
    for (unsigned pc : {16741u, 16961u, 17075u, 17107u}) {
        command(pc, 45, hero);
        command(pc + 16, 45, pc == 16741 || pc == 17107 ? bride : hero);
        for (unsigned offset : {0u, 16u}) {
            float x = (pc == 17075) != (offset != 0) ? -2.f : 2.f;
            std::memcpy(&ram[code + pc + offset + 4], &x, sizeof(x));
        }
    }
    command(17143, 48, bride);
    command(17155, 48, hero);
    command(25269, 29, hero);
    command(25285, 157, hero);
    command(25293, 29, bride);
    command(25309, 157, bride);
    for (unsigned step = 0; step < 4; ++step) {
        command(26922 + 172 * step, 45, bride);
        command(26938 + 172 * step, 45, hero);
    }
    command(29041, 155, bride);
    command(29061, 333, bride);
    command(29125, 162, hero);
    command(29131, 68, bride);
    const auto original = ram;
    FamilyEvents::Plan dance{m, code, 0, {}, {}};
    FamilyEvents::ballroom(dance, code);
    assert(dance.fit && dance.writes.size() == 26 && original == ram);
    for (const auto &[at, bytes] : dance.writes) {
        assert(bytes.size() == 1);
        ram[at] = bytes.front();
    }
    auto actor = [&](unsigned pc) { return m.half(code + pc + 2); };
    assert(m.word(code + 17111) == std::bit_cast<unsigned>(-2.f));
    assert(m.word(code + 17127) == std::bit_cast<unsigned>(2.f));
    assert(actor(17143) == hero && actor(17155) == bride);
    assert(actor(25269) == bride && actor(25285) == bride);
    assert(actor(25293) == hero && actor(25309) == hero);
    for (unsigned step = 0; step < 4; ++step) {
        assert(actor(26922 + step * 172) == hero);
        assert(actor(26938 + step * 172) == bride);
    }
    assert(actor(29041) == hero && actor(29061) == hero);
    assert(actor(29125) == bride && actor(29131) == hero);
    auto word = [&](unsigned at, unsigned value) { std::memcpy(&ram[at], &value, 4); };
    constexpr unsigned fiber = GuestEvents::home + 816 + 25608 + 72 * 15;
    constexpr unsigned dancer = GuestEvents::player + 992;
    std::memcpy(&ram[0x7b7840], "cdf3b", 6);
    word(0x704d34, code);
    word(0x7fb7b8, 2);
    ram[fiber + 5] = 1;
    word(fiber + 8, 29180);
    word(dancer + 284, 11);
    word(dancer + 288, 64);
    word(dancer + 332, 16);
    auto lift = [&](unsigned left) {
        word(dancer - 640 + 40, left);
        return FamilyEvents::ballroomLift(m);
    };
    assert(lift(30) == 0 && lift(27) == .5f && lift(24) == 1 && lift(15) == 1);
    assert(lift(6) == 1 && lift(3) == .5f && lift(0) == 0 && lift(31) == 0);
    word(dancer + 332, 0);
    assert(lift(15) == 0);
    word(dancer + 332, 16);
    word(fiber + 8, 28872);
    assert(lift(15) == 0);
    word(fiber + 8, 29180);
    for (unsigned partner : {bride, 78u}) {
        command(29125, 162, hero);
        command(29131, 68, partner);
        assert(lift(15) == 0);
    }
    std::copy(original.begin(), original.end(), ram.begin());
    command(29131, 68, 78);
    FamilyEvents::Plan unknown{m, code, 0, {}, {}};
    FamilyEvents::ballroom(unknown, code);
    assert(!unknown.fit && actor(17143) == bride && actor(29125) == hero);
}

static void localTranslation() {
    using namespace companions::story;
    constexpr Range ranges[]{
#include "../pc/story_ranges.inc"
    };
    unsigned next = 0;
    for (auto r : ranges) {
        assert(r.first >= next && r.count && r.target);
        next = r.first + r.count;
        assert(target(r.first) == r.target && target(next-1) == r.target + r.count-1);
    }
    assert(!target(0) && !target(next));
    Words words;
    words.table[1] = "unchanged";
    std::istringstream truncated("B5WORDS1");
    assert(!words.read(truncated) && words.table.at(1) == "unchanged");
    auto render = [](std::string body, std::string_view native = "", unsigned id = 0) {
        return Words::format("@a@b"+body+"@c0@", native, true, 2, false, id);
    };
    assert(render("A, B.") == "A\x81\x41 B\x81\x44");
    assert(render("%a001230") == "@\x8d\xc8@");
    assert(render("%a001260").empty());
    // Search, acquire and equip used to alternate languages on a JP disc.
    assert(render("%a000120 checks in front of %A0110%Xhim%Z%B0110%Xher%Z") ==
           "@\x90\xe6@ checks in front of them");
    assert(render("%A0110%Xhim%Z%B0110%Xher%Zself") == "themselves");
    assert(render("%a020010 takes %A0010%Xhis%Z%B0010%Xher%Z%C0010%Xits%Z %a020100",
                  "@W1@ @W2@",1008006) == "@W1@ takes their @W2@");
    assert(render("%A0110%Xhe%Z%B0110%Xshe%Z looks") == "the leader looks");
    assert(render("%A0110%Xhim%Z%B0110%Xher%Z%C0110%Xother%Z").empty());
    assert(render("%A0110%Xhim%Z%B0010%Xher%Z").empty());
    assert(render("%A0110%Xhim%Z%B0110%X@W1@%Z").empty());
    assert(render("%A0110%Xhim%Z%B0110%Xher%Z", "@SE1@").empty());
    assert(render("%H0860%Xone%Ymany%Z") == "many");
    assert(render("%O0960%Xone%Ytwo%Z") == "two");
    assert(render("%H0860%Xbroken").empty());
    assert(render("A", "@SE1@").empty() && render("A@W2@").empty());
    assert(render("%a040100", "@W2@", 1000050) == "@W2@");
    assert(render("%a040100", "@W1@", 1000050).empty());
    assert(render("%a040100", "@W2@", 1).empty());
    assert(render("%a000180 / %a020100", "@W3@ @W2@", 1000051) == "@W3@ / @W2@");
    assert(render("ok", "\x81\x40").size() == 2);
    assert(render(std::string(1000, 'q')).empty());

    for (auto entries : {std::span<const EnglishEntry>(Supplement::messages),
                         std::span<const EnglishEntry>(Supplement::continuations)}) {
        assert(std::is_sorted(entries.begin(),entries.end(),[](auto a, auto b) { return a.id < b.id; }));
        for (const auto &entry : entries)
            assert((entry.japanese || entry.english) && !entry.text.empty());
    }
    std::string voice;
    assert(Supplement::bind("@W1@@WT20@@W2@", "{2}~ {1}", true, voice) == "@W2@@WT20@ @W1@");
    assert(Supplement::bind("@W1@", "{1}{1}", true, voice).empty());
    assert(Supplement::bind("@W1@", "missing", true, voice).empty());
    assert(Supplement::bind("@WT20@", "missing", true, voice).empty());
    assert(Supplement::bind("@ATTACK@", "text", false, voice).empty());
    assert(Supplement::bind("", "@SE14@", true, voice).empty());
    assert(Supplement::lookup(1000002, true, "changed", true).empty());
    assert(words.resolve(1000001, "symbols", true, 1, false).origin == Words::Origin::inventory);

    // A translation can only replace a normal message. Keep the native
    // directory intact and refuse to overwrite unrelated memory.
    std::vector<unsigned char> ram(0x2000000);
    auto *bytes = ram.data();
    constexpr unsigned row = 0x500000, text = row + 32;
    unsigned directory[] = {5,1,text};
    std::memcpy(bytes+row,directory,sizeof directory);
    std::memcpy(bytes+text,"test",5);
    auto sample = [&](std::string result) {
        return bianca::detail::translation::message(bytes,row,
            [&](unsigned id, std::string_view original, unsigned, bool) {
                assert(id == 5 && original == "test");
                return result;
            });
    };
    assert(sample("") == row && sample(std::string(901,'!')) == row);
    constexpr unsigned slot = 0x80000 + 5*1024;
    bytes[slot+100] = 1;
    assert(sample("new") == row);
    bytes[slot+100] = 0;
    assert(sample("new") == slot+16);
    assert(!std::memcmp(bytes+slot+32,"new",4) && !std::memcmp(bytes+row,directory,sizeof directory));
    assert(!std::memcmp(bytes+text,"test",5));
    // A translated record must remain navigable from its first page to its last.
    unsigned pages[] = {1000521,2,text};
    std::memcpy(bytes+row,pages,sizeof pages);
    std::memcpy(bytes+text,"one\0two",8);
    auto multiple = [&](std::string line) {
        return bianca::detail::translation::message(bytes,row,
            [&](unsigned id, std::string_view original, unsigned, bool) {
                assert(id == pages[0] && original == std::string_view("one\0two",7));
                return line;
            });
    };
    assert(multiple("first") == row);
    assert(multiple(std::string("first\0",6)) == row);
    assert(multiple(std::string("a\0b\0c",5)) == row);
    auto translated = multiple(std::string("first\0second",12));
    assert(translated != row && bytes[translated+4] == 2);
    assert(!std::memcmp(bytes+translated+16,"first\0second",13));
    assert(!std::memcmp(bytes+row,pages,sizeof pages) && !std::memcmp(bytes+text,"one\0two",8));
    std::memcpy(bytes+text,"test",5);
    bianca::detail::translation::Labels edits;
    edits.changes = {{text,"old","test"},{text+8,"lost","test"}};
    edits.restore(bytes);
    assert(!std::memcmp(bytes+text,"old",3) && !bytes[text+8] && edits.changes.empty());
    unsigned limit = 0;
    for (auto rule : combat) {
        assert(rule.index >= limit && rule.index < 511);
        assert(rule.slot <= 5 && rule.other <= 5);
        limit = rule.index + 1;
    }
    assert(action({0,0,10,1}, "@a@b%0%a020010 runs!@c0@") == "@W1@ runs!");
    assert(action({0,0,10,1}, "@a@b%a020020@c0@").empty());
    assert(action({0,0,10,1}, "@a@b@W1@@c0@").empty());
    auto put = [&](unsigned at, unsigned value) { std::memcpy(bytes+at,&value,4); };
    put(0x7047b4,0x7493c0);
    put(0x7493c0,0x41525043);
    put(0x7047c4,0x74e1b0);
    put(0x7047d0,0x7526c0);
    put(0x7526c0,0x52504d49);
    put(0x7047d8,0x75c960);
    put(0x7047d4,0x7526e0);
    put(0x762fc0,20u<<16);
    put(0x762fc4,40);
    auto bank = bytes+0x7633c0;
    std::memset(bank,'a',18);
    std::memcpy(bank+20,"a\0b",3);
    auto subjects = bytes + 0x6dba08;
    std::memset(subjects, 'a', 14);
    std::memcpy(subjects + 16, "%s123456", 8);
    std::memcpy(subjects + 32, "%s12", 4);
    std::memcpy(subjects + 40, "%s12345678901234", 16);
    auto original = std::vector<unsigned char>(subjects, subjects + 64);
    auto audio = reinterpret_cast<char *>(bytes+0x6d9e20);
    const std::string digits = " \x82\x50 \x82\x51 \x82\x52 \x82\x53 \x82\x54";
    const std::string effects = "\x81\x40" + std::string(10,'a') + digits;
    const std::string channels = "\x81\x40     " + std::string(18,'b');
    std::memcpy(audio, effects.c_str(), effects.size()+1);
    std::memcpy(audio+32, channels.c_str(), channels.size()+1);
    auto plan = reinterpret_cast<char *>(bytes+0x6da750);
    std::memcpy(plan, "\x81\x40" "123456789012", 15);
    std::memcpy(plan+32, "\x81\x40" "12345678", 11);
    edits.update(bytes,true,[](unsigned) { return std::string{}; }, {}, {}, {},
                 [](unsigned) { return std::string("ok"); });
    assert(std::string_view(audio).ends_with(digits) && std::string_view(audio).find("SFX") == 2);
    assert(std::string_view(audio+32).find("Stereo    Mono") == 7);
    assert(std::string_view(plan).substr(2) == "Tidy");
    assert(std::string_view(plan+32).substr(2) == "Setup");
    assert(!std::memcmp(subjects, "The enemy are", 14));
    assert(!std::memcmp(subjects + 32, "%s is", 6));
    assert(!std::memcmp(subjects + 40, "%s defeated", 11));
    assert(!std::memcmp(bank,"Ok",2));
    assert(std::all_of(bank+2,bank+20,[](auto c) { return c == 0; }));
    assert(!std::memcmp(bank+20,"a\0b",3));
    edits.restore(bytes);
    assert(std::all_of(bank,bank+18,[](auto c) { return c == 'a'; }));
    assert(std::equal(original.begin(), original.end(), subjects));
    assert(audio == effects && audio+32 == channels);
    assert(std::string_view(plan).size() == 14 && std::string_view(plan+32).size() == 10);
    subjects[32] = 'x';
    edits.update(bytes,true,[](unsigned) { return std::string{}; }, {}, {}, {},
                 [](unsigned) { return std::string{}; });
    assert(subjects[0] == 'a' && subjects[16 + 2] == '1' && subjects[40 + 2] == '1');
    edits.restore(bytes);
    Library lib;
    Glyph g{};
    g.code = 0x00e9;
    g.sjis = '?';
    assert(lib.spanishCell(g) == '?');
    lib.spanish = true;
    assert(lib.spanishCell(g) == '$');
}

static void iconBounds() {
    using ds_overlay::Icon;
    std::array<std::uint32_t, 1024> cell{};
    cell.fill(0x00ffffff);
    assert(!Icon::measure(cell.data()).width);
    // Synthetic masks with known extents and opaque pixel counts.
    const auto mask = [&](unsigned w, unsigned h, unsigned ink, unsigned offset = 0) {
        cell.fill(0x00ffffff);
        for (unsigned i = 0; i + 1 < ink; ++i)
            cell[offset + i / w * 32 + i % w] = 0xff000000;
        cell[offset + (h - 1) * 32 + w - 1] = 0xff000000;
        return Icon::measure(cell.data());
    };
    const auto padded = mask(16, 16, 160, 169), full = mask(32, 32, 640);
    assert(padded.offset == 169 && padded.width == 16 && padded.height == 16);
    assert(!full.offset && full.width == 32 && full.height == 32);
    const auto shirt = mask(28, 28, 495), seed = mask(23, 15, 223), map = mask(30, 29, 435);
    const auto thin = mask(21, 21, 133), wide = mask(30, 13, 298);
    for (float scale : {.75f, 1.f}) {
        const unsigned space = unsigned(ds_overlay::ItemColumns::iconWidth * scale + .5f);
        for (unsigned height : {12u, 14u, 15u}) {
            auto a = padded.fit(scale, space, height), b = full.fit(scale, space, height);
            assert(a.h == height && a.h == b.h && a.w == b.w);
            const auto area = [&](const Icon &icon, unsigned ink) {
                const auto size = icon.fit(scale, space, height);
                assert(size.w <= space && size.h <= 18);
                return float(ink * size.w * size.h) / (icon.width * icon.height);
            };
            // Equal heights used to give the seed nearly twice the map's area.
            const float target = area(shirt, 495);
            const float tolerance = height == 14 ? .08f : .16f;
            assert(std::abs(area(seed, 223) / target - 1) < tolerance);
            assert(std::abs(area(map, 435) / target - 1) < tolerance);
            assert(thin.fit(scale, space, height).h <= 18);
            assert(wide.fit(scale, 6, height).w == 6);
        }
    }
}

static void itemColumns(bool korean) {
    for (const float scale : {.75f, 1.f}) {
        for (const unsigned width : {192u, 288u}) {
            const unsigned left = 100;
            const auto clip = left | (uint64_t(left + unsigned(width * scale) - 1) << 16) |
                              (uint64_t(54) << 32) | (uint64_t(327) << 48);
            auto columns = ds_overlay::ItemColumns::list(clip, scale, korean);
            assert(columns.gutter == (width == 192 ? 36 : 28) - (korean ? 6u : 0u));
            assert(columns.compact() == (width == 288));
            float x = left + 16 * scale, right = x + 16 * scale, y = 102, bottom = 118;
            columns.cursor(x, right, y, bottom);
            // The visible triangle spans 3.6..12.7 of the sprite's 16 units.
            const float tip = x + (right - x) * 12.7f / 16;
            assert(x + (right - x) * 3.6f / 16 > left + 5 * scale);
            assert(y + bottom == 220);
            const float glyphWidth = scale == 1.f ? 15.3125f : 11.4375f;
            constexpr float glyphHeight = 20.125f;
            float mark = left + 8 * scale, end = mark + glyphWidth;
            float top = 100, base = top + glyphHeight;
            float sx = mark + 1.5f * scale, sr = end + 1.5f * scale;
            float sy = top + 1.5f, sb = base + 1.5f;
            columns.equipped(mark, end, top, base, false);
            columns.equipped(sx, sr, sy, sb, true);
            assert(std::abs((end - mark) / glyphWidth - (base - top) / glyphHeight) < .0001f);
            assert(std::abs(top + base - (200 + glyphHeight)) < .0001f);
            assert(sx - mark == 1.5f * scale && sr - end == 1.5f * scale);
            assert(sy - top == 1.5f && sb - base == 1.5f);
            assert(tip < mark);
            assert(mark + (end - mark) * .55f < columns.iconLeft());
            float label = left + columns.gutter * scale, last = label + 15 * scale;
            columns.label(label, last, false);
            assert(columns.iconLeft() + columns.iconWidth * scale < label);
            assert(last - label == 15 * scale);
            float price = left + 188 * scale, priceEnd = price + 15 * scale;
            columns.label(price, priceEnd, false);
            assert(price == left + 188 * scale && priceEnd == left + 203 * scale);
            assert(!ds_overlay::ItemColumns::list(clip - (uint64_t(1) << 48), scale, korean).gutter);
        }
    }
}

int main() {
    iconBounds();
    itemColumns(false);
    itemColumns(true);
    assert(ds_overlay::key("Cypress\xafStick") == ds_overlay::key("cypress stick"));
    assert(ds_overlay::key("\x82\x76\x82\x89") == ds_overlay::key("Wi"));
    assert(ds_overlay::key("\x82").empty());
    // A space on the Korean disc is a kana in a Japanese name.
    assert(ds_overlay::key("\x8b\x91\x83\x7e\x8a\x93", 0x837e) == ds_overlay::key("\x8b\x91\x8a\x93"));
    assert(ds_overlay::key("\x8b\x91\x83\x7e\x8a\x93").size() == 3);
    localTranslation();
    ballroom();
    reactionKeys();
    storyChoice();
    sharedCostume();
    wardrobe();
    std::istringstream incomplete("B5TALK01");
    assert(!Library{}.load(incomplete));
    koreanText();
    conversationTopics();
    neighborhood();
    realmChat();
    family();
    proposal();
    guestDialogue();
    household();
    resident(true);
    resident(false);
    resident(false, true);
    growth();
}
