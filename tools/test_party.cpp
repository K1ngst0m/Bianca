#include "party_example.hpp"
#include "../engine/extensions.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
using namespace bianca;
using namespace bianca::party;

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "failed at %d\n", __LINE__);                                                \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (false)
template <class F> void reject(F f) {
    try {
        f();
    } catch (const std::invalid_argument &) {
        return;
    }
    std::abort();
}
int main() {
    auto packs = example::packs();
    Party p;
    p.install(packs);
    const std::string_view flags[]{"route.open"};
    const Place here{"hill", flags};
    const std::string_view assets[]{"guild.coat", "guild.run", "guild.face"};
    const char *id = "guild.scout";
    using L = Language;
    CHECK(!p.begin(here, L::ar));
    CHECK(!p.join("unknown.id") && p.join(id) && !p.join(id));
    CHECK(!p.begin({"lake", flags}, L::en));
    CHECK(p.resolve(id, assets)->motion == "guild.run");
    CHECK(p.resolve(id, {})->model.empty());
    CHECK(p.begin({"hill", {}}, L::ar));
    CHECK(p.reading()->id == "route.watch" && !p.reading()->rtl() && p.reading()->language == L::en);
    CHECK(p.reading()->portrait.empty());
    CHECK(!p.finish());
    p.cancel();
    CHECK(p.history(L::en).empty());
    for (auto lang : {L::en, L::zh, L::ja, L::ar}) {
        CHECK(p.begin(here, lang, assets));
        auto &q = *p.reading();
        CHECK(q.language == lang && q.id == "route.trail" && q.speaker == id && q.portrait == "guild.face");
        CHECK(q.rtl() == (lang == L::ar) && q.text.find("12") != std::string::npos);
        CHECK(!p.begin(here, L::en));
        p.reveal(1);
        CHECK(q.visibleBytes == (lang == L::ar ? 4u : lang == L::en ? 1u : 3u));
        p.reveal(100);
        CHECK(p.finish() && !p.finish());
    }
    CHECK(p.history(L::ja).size() == 4);
    CHECK(p.begin(here, L::ar));
    p.reveal(2);
    const Binding b{std::string(64, 'a'), "solo", 4, std::string(64, 'b')};
    auto bytes = p.save(b);
    CHECK(p.leave(id) && !p.active(id) && !p.reading() && !p.battle());
    CHECK(p.restore(b, bytes) && p.active(id) && p.reading()->visibleBytes == 6 && p.reading()->rtl());
    CHECK(p.save(b) == bytes);
    CHECK(!p.restore(b, bytes.substr(0, bytes.size() - 1)));
    CHECK(!p.restore(b, std::string(16385, 'x')));
    CHECK(!p.restore(b, bytes + "end\n"));
    auto bad = bytes;
    bad[bad.size() - 6] = '5';
    CHECK(!p.restore(b, bad) && p.save(b) == bytes);
    CHECK(p.battle()->member == id);
    Outcome result{Result::victory, 100, 70};
    CHECK((p.battle()->rule.apply(result) == Outcome{Result::victory, 200, 210}));
    for (auto event : {Result::unresolved, Result::escape, Result::defeat}) {
        result.result = event;
        CHECK(p.battle()->rule.apply(result) == result);
    }
    reject([] { support({0, 1}); });
    p.install({});
    CHECK(!p.active(id) && !p.resolve(id, assets) && !p.battle() && p.history(L::en).empty() && !p.reading());
    CHECK(p.restore(b, bytes) && !p.active(id));
    std::reverse(packs.begin(), packs.end());
    p.install(packs);
    CHECK(p.active(id) && p.history(L::ar).size() == 4);
    auto old = "party 1\n" + b.name() + "\nmember guild.scout\nend\n";
    CHECK(p.restore(b, old) && p.active(id) && p.history(L::en).empty());
    CHECK(p.save(b).starts_with("party 2\n"));
    for (int i = 0; i < 70; i++) {
        CHECK(p.begin(here, L::en));
        p.reveal(100);
        CHECK(p.finish());
    }
    CHECK(p.history(L::ar).size() == 64);
    for (auto wrong : {Binding{b.disc, "other", 4, b.log}, Binding{b.disc, b.profile, 5, b.log},
                       Binding{b.log, b.profile, 4, b.disc}, Binding{b.disc, b.profile, 4, b.disc}})
        CHECK(!p.restore(wrong, old));
    auto invalid = [&](auto change) {
        auto copy = packs;
        change(copy[0], copy[1]);
        reject([&] { p.install(copy); });
        CHECK(p.active(id));
    };
    invalid([](Pack &p, Pack &) { p.version = 2; });
    invalid([](Pack &p, Pack &) { p.actors[0].model = "../x"; });
    invalid([](Pack &p, Pack &) { p.id = "route"; });
    invalid([](Pack &p, Pack &) { p.dependencies = {"route"}; });
    invalid([](Pack &, Pack &p) { p.dependencies = {"missing"}; });
    invalid([](Pack &, Pack &p) { p.lines[0].speaker = "other.id"; });
    invalid([](Pack &, Pack &p) { p.lines[1].id = p.lines[0].id; });
    invalid([](Pack &, Pack &p) { p.lines[0].text[1] = std::string(2049, 'a'); });
    invalid([](Pack &, Pack &p) { p.lines[0].text[0] = "\xed\xa0\x80"; });
    invalid([](Pack &, Pack &p) { p.lines[0].text[2] = "\xe2\x80"; });
    invalid([](Pack &p, Pack &) { p.actors[0].support.gold = 9; });
}
