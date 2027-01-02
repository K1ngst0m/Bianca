#pragma once
#include "companion_gear.hpp"
#include "guest_events.hpp"
#include "family_events.hpp"
#include "field.hpp"
#include "story.hpp"
#include <string>
#include <vector>

namespace bianca::detail {
// Keep the host's exclusive party slot, but commit the identity only on
// the guest's own engagement thread, after both questions were accepted.
struct BrideAdapter {
    using Memory = bianca::detail::Memory;
    using M = bianca::Milestone;
    static constexpr unsigned record = GuestActor::record, size = 0x2000000;
    static constexpr std::string_view original = "\x83\x74\x83\x8d\x81\x5b\x83\x89";
    static constexpr std::string_view name = GuestActor::name;
    Progression curve;
    unsigned loaded{}, common{};
    std::string room;
    bool world{};
    struct Edit {
        unsigned address;
        std::string before, after;
    };
    std::vector<Edit> changes;
    bool chosen(const uint8_t *ram) const { return GuestActor::saved({{ram, size}}); }
    bool interested(const uint8_t *ram) const {
        return loaded || common || curve.applied || chosen(ram) || ItemTable::active({{ram, size}});
    }
    static bool atChoice(const bianca::Story &flags, const bianca::Field &f) {
        if (flags.test(M::waterRing) != true || flags.test(M::spouseChosen) != false ||
            flags.test(M::secondGeneration) != false)
            return false;
        bool blue = false, gold = false;
        for (auto &a : f.actors()) {
            if (!a.attached || a.role != bianca::Role::resident || !a.actor.pose.valid)
                continue;
            auto p = a.actor.pose.xyz;
            if (std::abs(p[2] - 63.f) > 1.f)
                continue;
            blue |= a.actor.model == 74 && std::abs(p[0] + 90.f) < 1;
            gold |= a.actor.model == 67 && std::abs(p[0] + 50.f) < 1;
        }
        return blue && gold;
    }
    // Do not assume the contents at a recycled scene address are ours.
    void undo(uint8_t *ram) {
        for (auto &e : changes)
            if (!std::memcmp(ram + e.address, e.after.data(), e.after.size()))
                std::memcpy(ram + e.address, e.before.data(), e.before.size());
        changes.clear();
        loaded = common = 0;
    }
    void edit(uint8_t *ram, unsigned address, std::string after) {
        if (after.empty() || address < 0x480000 || address >= size || after.size() > size - address ||
            changes.size() >= 2048)
            return;
        std::string before(reinterpret_cast<char *>(ram + address), after.size());
        if (before == after)
            return;
        std::memcpy(ram + address, after.data(), after.size());
        changes.push_back({address, std::move(before), std::move(after)});
    }
    // The appearance adapter owns no geometry. Keep poses, shadows, clipping
    // and animation on the native rig. Match the complete outfit palette.
    template <class Paint>
    void costume(uint8_t *ram, const bianca::Field &f, Paint paint, bool nextGeneration) {
        Memory m{{ram, size}};
        for (auto &a : f.actors()) {
            const auto model = a.actor.model;
            if ((model == 69 || model == 71) && a.attached && a.actor.slot < 32) {
                // The first texture contains the hair. The second has the
                // children's outfits. The stone and gold variants are distinct.
                const bool son = model == 69;
                unsigned node = 0x9363a0 + 656 * a.actor.slot;
                unsigned root = m.word(node + 532), length = son ? 0x1e900 : 0x1c300;
                if (root < 0x480000 || root > size - length - 128 || m.word(node + 528) != root + 128 ||
                    m.word(root + 20) != length ||
                    m.string(root + 138, 24, true) != (son ? "musuko_blue_base" : "musume_blue_base"))
                    continue;
                unsigned at = root + length - 0x4940;
                std::span<const uint8_t> palette{ram + at, 1024};
                if (companionHash(palette) != (son ? 0xbce114a3 : 0xe8f63752))
                    continue;
                auto hair = paint(model, palette);
                if (hair.size() == palette.size()) {
                    edit(ram, at, std::move(hair));
                    std::fprintf(stderr, "[party] Family hair for child %u\n", model);
                }
                continue;
            }
            // A party member and a local resident can share model 74.
            // Do not recolour the resident's source texture in either house.
            if (model == 74 && ((room == "mhm2f1" && nextGeneration) || room == "mhm1f2")) {
                if (a.attached && a.member && a.member->record == 5)
                    GuestEvents::dress(ram, m, a.actor.index, false,
                                       [&](bool, std::span<const uint8_t> c) { return paint(74u, c); });
                continue;
            }
            bool wedding = model == 57;
            if (!a.attached || (!wedding && (a.actor.model != 74 || room == "spout2")) || a.actor.slot >= 32)
                continue;
            unsigned node = 0x9363a0 + 656 * a.actor.slot;
            unsigned root = m.word(node + 532);
            if (root < 0x480000 || root > size - 0x1c480 || m.word(node + 528) != root + 128 ||
                m.word(root + 20) != (wedding ? 0x1c400 : 0x14380) ||
                m.string(root + 138, 16, true) != (wedding ? "flora_yome_base" : "flora_base"))
                continue;
            unsigned at = root + (wedding ? 0x17ac0 : 0x13fc0);
            uint32_t hash = companionHash({ram + at, 1024});
            if (hash != (wedding ? 0x2f2ef6dc : 0x045f10ad))
                continue;
            auto palette = paint(model, {ram + at, 1024});
            if (palette.size() != 1024)
                continue;
            edit(ram, at, std::move(palette));
            std::fprintf(stderr, "[party] Debora field costume\n");
        }
    }
    void words(uint8_t *ram, unsigned base, std::string_view language) {
        const bool english = language == "en" || language == "es" || language == "it";
        Memory m{{ram, size}};
        if (base < 0x480000 || base > size - 16 || m.word(base) != 0x4144534d ||
            m.word(base + 12) != base + 16)
            return;
        unsigned count = m.word(base + 8);
        if (count > 16384 || count > (size - base - 16) / 12)
            return;

        for (unsigned i = 0; i < count; i++) {
            unsigned row = base + 16 + 12 * i, at = m.word(row + 8);
            if (at < base + 16 + 12 * count || at > size - 4096 || at - base > 0x100000)
                continue;
            for (unsigned j = 0; j < ram[row + 4] && j < 32 && at < size - 4096; ++j) {
                auto raw = m.string(at, 4096, true);
                if (raw.empty())
                    break;
                std::string replacement(raw);
                for (size_t pos = 0; (pos = replacement.find(original, pos)) != std::string::npos;
                     pos += name.size())
                    replacement.replace(pos, original.size(), name);
                // Both names have three cells on the Korean disc.
                constexpr std::string_view flora = "\x84\xa9\x83\xa3\x81\x53";
                for (size_t pos = 0; language == "ko" && (pos = replacement.find(flora, pos)) != std::string::npos;
                     pos += flora.size())
                    replacement.replace(pos, flora.size(), GuestActor::hangul);
                if (english) {
                    // Keep the byte budgets of translated pages. Recover the
                    // extra byte from a following or preceding space.
                    for (size_t pos = 0; (pos = replacement.find("Flora", pos)) != std::string::npos;
                         pos += 6)
                        replacement.replace(pos, 5, "Debora");
                    auto compact = [&](std::string_view pattern, std::string_view shorter) {
                        while (replacement.size() > raw.size()) {
                            auto pos = replacement.find(pattern);
                            if (pos == std::string::npos)
                                break;
                            replacement.replace(pos, pattern.size(), shorter);
                        }
                    };
                    compact("Debora: ", "Debora:");
                    compact("  ", " ");
                    compact(": ", ":");
                    compact(", ", ",");
                    if (replacement.size() > raw.size())
                        replacement = raw;
                }
                if (replacement != raw) {
                    replacement.resize(raw.size(), j + 1 < ram[row + 4] ? ' ' : 0);
                    edit(ram, at, std::move(replacement));
                }
                at += unsigned(raw.size() + 1);
            }
        }
    }
    static unsigned cursor(const uint8_t *ram) { return Memory{{ram, size}}.word(0x745a64); }
    void restore() {
        loaded = common = 0;
        guest.reset();
        changes.clear();
    }
    // The three barrier callbacks do not read the field MSDA. Point
    // their own dialogue runs at the imported pages. The battle script
    // continues to handle intervention, revival, damage and timing.
    static constexpr unsigned speech = 0xde000, sig = 0x31515342;
    static constexpr unsigned hooks[]{0x7042fc, 0x704300, 0x70430c};
    static constexpr unsigned originals[]{0x6e7a90, 0x6e7bc0, 0x6e7c50};
    static void endBattle(uint8_t *ram) {
        Memory m{{ram, size}};
        if (m.word(speech) != sig)
            return;
        for (unsigned i = 0; i < 3; ++i)
            if (m.word(hooks[i]) == speech + 16 + 1024 * i)
                std::memcpy(ram + hooks[i], originals + i, 4);
        std::memset(ram + speech, 0, 3088);
    }
    template <class Text> static void intervention(uint8_t *ram, const Text &text) {
        Memory m{{ram, size}};
        if (m.word(speech) == sig || m.string(0x7b7840, 16, true) != "tbf10c")
            return;
        for (unsigned i = 0; i < 3; ++i)
            if (m.word(hooks[i]) != originals[i])
                return;
        if (std::any_of(ram + speech, ram + speech + 3088, [](uint8_t c) { return c != 0; }))
            return;
        std::string series[3];
        for (unsigned i = 0; i < 10; ++i) {
            auto page = text.battle(16908 + i);
            if (page.empty() || page.size() > 160)
                return;
            auto &run = series[i < 7 ? 0 : i < 9 ? 1 : 2];
            if (i == 1 || i == 2 || i == 3 || i == 5 || i == 7)
                run += "@HP@";
            run += page;
            run.push_back(0);
        }
        // The last cue is followed by one blank beat in both editions.
        series[2] += "\x81\x40";
        for (auto &s : series)
            if (s.size() >= 1022)
                return;
        for (unsigned i = 0; i < 3; ++i) {
            auto to = speech + 16 + 1024 * i;
            std::memcpy(ram + to, series[i].data(), series[i].size());
            std::memcpy(ram + hooks[i], &to, 4);
        }
        std::memcpy(ram + speech, &sig, 4);
        std::fprintf(stderr, "[party] Tower intervention installed\n");
    }
    template <class Library, class Text> void battle(const Library &lib, uint8_t *ram, const Text &text) {
        if (chosen(ram)) {
            intervention(ram, text);
            Wardrobe::apply(ram, lib);
            curve.apply({ram, size}, lib.levels, true);
        }
    }
    template <class Library, class Paint, class Text>
    void update(const Library &lib, const bianca::Session &s, const bianca::Story &flags, uint8_t *ram,
                Paint paint, Text text) {
        const auto &v = s.view();
        endBattle(ram);
        Memory m{{ram, size}};
        if (v.map == "mhm1f1" && !chosen(ram) && flags.test(M::floraChosen) == true &&
            flags.test(M::spouseChosen) == true && GuestEvents::committed(m) && m.half(record + 54) == 5 &&
            m.half(record + 56) == 5) {
            std::memset(ram + record + 58, 0, 10);
            std::memcpy(ram + record + 58, name.data(), name.size());
            Adventure::set(ram, Adventure::debora);
            std::fprintf(stderr, "[party] Debora proposal committed\n");
        }
        const bool active = chosen(ram) && flags.test(M::floraChosen) == true;
        if (active || curve.applied)
            curve.apply({ram, size}, lib.levels, active);
        if (!active) {
            Wardrobe::restore(ram);
            if (!changes.empty() || loaded)
                undo(ram);
            return;
        }
        GuestActor::localize(ram, s.language());
        Wardrobe::apply(ram, lib);
        if (flags.test(M::spouseJoined) == true && m.word(record + 328) == 1 && m.word(record + 220) == 0) {
            // Transfer the actual cartridge recruit's initial level and attributes.
            // Equipment and learned commands stay in the host item/ability namespaces.
            auto h = [&](unsigned i) { return unsigned(lib.initial[i]) + 256u * lib.initial[i + 1]; };
            if (h(6) == 10 && h(0) == 8578 && h(18) == 102 && h(20) == 35 && h(8) == 32 && h(10) == 41 &&
                h(12) == 52 && h(14) == 30 && h(16) == 53) {
                auto put = [&](unsigned p, unsigned n) { std::memcpy(ram + record + p, &n, 4); };
                std::memcpy(ram + record + 70, lib.initial.data() + 8, 10);
                Wardrobe::equip(ram);
                put(220, h(0));
                put(328, h(6));
                put(332, h(18));
                put(336, h(18));
                put(340, h(20));
                put(344, h(20));
                std::fprintf(stderr, "[party] Debora joined at level %u\n", h(6));
            }
        }
        // In the hall both sisters must retain their real names and materials.
        if (v.map == "mhm1f1" && flags.test(M::spouseJoined) != true)
            return;
        if (v.scene == bianca::Scene::field || v.scene == bianca::Scene::world) {
            unsigned system = m.word(0x9a14e0), scene = m.word(0x9a14e4);
            if (system != common || scene != loaded || v.map != room ||
                world != (v.scene == bianca::Scene::world)) {
                world = v.scene == bianca::Scene::world;
                undo(ram);
                room = v.map;
                common = system;
                loaded = scene;
                words(ram, system, s.language());
                if (lib.pages.contains(40057)) {
                    if (FamilyEvents::install(ram, world ? std::string_view{"world"} : std::string_view{room},
                                              text, flags.test(M::spouseJoined) == true,
                                              flags.test(M::secondGeneration) == true, v.party))
                        loaded = m.word(SceneBank::pointer);
                    else
                        loaded = 0;
                } else if (!world)
                    words(ram, scene, s.language());
            }
            bianca::Field f;
            if (s.field(v.stamp, f))
                costume(ram, f, paint, flags.test(M::secondGeneration) == true);
        }
    }
};
} // namespace bianca::detail
