#pragma once
#include "supplies.hpp"

namespace bianca {
// Shared scene calls. Names capture the observed effect, independent of
// which story route uses the call. Leave unresolved selectors untyped.
struct Routine {
    enum class Kind {
        queueParticles = 0,
        startSource = 1,
        iceBurst = 2,
        leaderBurst = 3,
        continuePrompt = 4,
        resetChannels = 5,
        markInterlude = 6,
        clearBlend = 9,
        depart = 12,
        seasons = 23,
        grapple = 27,
        captureProgress = 28,
        resumeStory = 29,
        startParticles = 32,
        stopParticles = 33,
        leaveField = 7,
        promoteCompanion = 10,
        requestEncounter = 14,
        openWallet = 15,
        updateWallet,
        closeWallet,
        queueEffect = 18,
        afflictFront = 19,
        leadWithHero,
        familyLineup,
        moveCubToRear,
        resetRoute = 24,
        removeEscort,
        rememberMonsters,
        rememberOrder = 30,
        restoreOrder,
        rememberTime = 34,
        restoreTime,
        exchangeKeepsake,
        allowReserve,
        lockReserve,
        clearStatuses,
        rememberGear,
        restoreGear,
        hideFormation,
        facePredecessor
    };
    Kind kind;
    std::string_view name() const {
        using K = Kind;
        switch (kind) {
        case K::queueParticles:
            return "queue-particles";
        case K::startSource:
            return "start-source";
        case K::iceBurst:
            return "ice-burst";
        case K::leaderBurst:
            return "leader-burst";
        case K::continuePrompt:
            return "continue-prompt";
        case K::resetChannels:
            return "reset-channels";
        case K::markInterlude:
            return "mark-interlude";
        case K::clearBlend:
            return "clear-blend";
        case K::depart:
            return "depart";
        case K::seasons:
            return "seasons";
        case K::grapple:
            return "grapple";
        case K::captureProgress:
            return "capture-progress";
        case K::resumeStory:
            return "resume-story";
        case K::startParticles:
            return "start-particles";
        case K::stopParticles:
            return "stop-particles";
        case K::leaveField:
            return "leave-field";
        case K::promoteCompanion:
            return "promote-companion";
        case K::requestEncounter:
            return "request-encounter";
        case K::openWallet:
            return "open-wallet";
        case K::updateWallet:
            return "update-wallet";
        case K::closeWallet:
            return "close-wallet";
        case K::queueEffect:
            return "queue-effect";
        case K::afflictFront:
            return "afflict-front";
        case K::leadWithHero:
            return "lead-with-hero";
        case K::familyLineup:
            return "family-lineup";
        case K::moveCubToRear:
            return "move-cub-to-rear";
        case K::resetRoute:
            return "reset-route";
        case K::removeEscort:
            return "remove-escort";
        case K::rememberMonsters:
            return "remember-monsters";
        case K::rememberOrder:
            return "remember-order";
        case K::restoreOrder:
            return "restore-order";
        case K::rememberTime:
            return "remember-time";
        case K::restoreTime:
            return "restore-time";
        case K::exchangeKeepsake:
            return "exchange-keepsake";
        case K::allowReserve:
            return "allow-reserve";
        case K::lockReserve:
            return "lock-reserve";
        case K::clearStatuses:
            return "clear-statuses";
        case K::rememberGear:
            return "remember-gear";
        case K::restoreGear:
            return "restore-gear";
        case K::hideFormation:
            return "hide-formation";
        case K::facePredecessor:
            return "face-predecessor";
        }
        return {};
    }
    static std::optional<Routine> read(const Instruction &i) {
        if (i.opcode != 283 || i.operands[0] > 43)
            return {};
        Routine r{Kind(i.operands[0])};
        if (r.name().empty())
            return {};
        return r;
    }
    // Side effects on story flags are separate from direct script writes.
    std::span<const ScriptFlag> writes() const {
        static constexpr ScriptFlag departure[]{{0, 16, FlagAccess::set}};
        static constexpr ScriptFlag resume[]{
            {0, 7, FlagAccess::set}, {0, 11, FlagAccess::set}, {0, 920, FlagAccess::set}};
        if (kind == Kind::depart)
            return departure;
        if (kind == Kind::resumeStory)
            return resume;
        return {};
    }
    std::optional<unsigned> menuPage() const {
        if (kind == Kind::continuePrompt)
            return 46;
        if (kind == Kind::resumeStory)
            return 47;
        return {};
    }
    // Predict the record order before any subsequent field-actor refresh.
    // A missing story snapshot must never select a default route.
    std::optional<Formation> order(const Supplies &s, const Story *story = nullptr) const {
        using K = Kind;
        if (kind == K::familyLineup) {
            if (!story || s.stamp != story->stamp)
                return {};
            auto route = story->bit(0, 206, 0);
            if (!route)
                return {};
            return Formation{{0, *route ? 5u : 2u, 6, 7}, 4, 4};
        }
        Formation f;
        if (s.party.empty() || s.party.size() > 8 || !s.active || s.active > s.party.size() || s.active > 4)
            return {};
        f.active = s.active;
        for (auto &p : s.party)
            f.records[f.size++] = p.stats.record;
        switch (kind) {
        case K::restoreOrder: {
            if (!s.scene.order)
                return {};
            auto &stored = *s.scene.order;
            if (!stored.active || stored.active > 4 || stored.active > f.size || stored.size > 8)
                return {};
            f.active = stored.active;
            std::copy_n(stored.records.begin(), std::min(stored.size, f.size), f.records.begin());
            break;
        }
        case K::rememberOrder:
            break;
        case K::promoteCompanion:
            for (unsigned j = 0; j < f.size; ++j)
                if (f.records[j] == 2) {
                    if (j >= f.active) {
                        std::swap(f.records[j], f.records[std::min(f.active, 3u)]);
                        f.active = std::min(f.active + 1, 4u);
                    }
                    break;
                }
            break;
        case K::leadWithHero:
            for (unsigned j = 0; j < f.size; ++j)
                if (!s.party[j].character) {
                    std::rotate(f.records.begin(), f.records.begin() + j, f.records.begin() + j + 1);
                    break;
                }
            break;
        case K::moveCubToRear:
            for (unsigned j = 0; j < f.active; ++j)
                if (auto c = s.party[j].character; c == 16 || c == 17) {
                    std::rotate(f.records.begin() + j, f.records.begin() + j + 1, f.records.begin() + f.size);
                    // Removal clamps the front to the shortened party before rejoining.
                    f.active = std::min(f.active, f.size - 1);
                    if (f.active > 1)
                        --f.active;
                    break;
                }
            break;
        default:
            return {};
        }
        return f;
    }
    std::optional<unsigned> status(const Supplies &s, unsigned rank) const {
        if (rank >= s.party.size())
            return {};
        auto &c = s.party[rank];
        if (kind == Kind::clearStatuses)
            return 0;
        if (kind != Kind::afflictFront)
            return {};
        if (rank >= s.active || !c.stats.hp)
            return c.status;
        return c.status | (c.stats.maxMp ? 256u : 128u);
    }
    static std::array<uint16_t, 12> retainedGear(const Carrier &hero) {
        std::array<uint16_t, 12> items{};
        unsigned count = 0;
        for (unsigned j = 0; j < items.size(); ++j)
            if (hero.equipped[j] != Gear::none)
                items[count++] = hero.stats.items[j];
        return items;
    }
    static std::vector<uint16_t> retainedMonsters(const Supplies &s) {
        std::vector<uint16_t> ids;
        for (auto &p : s.party)
            if (p.character >= 18 && ids.size() < 3)
                ids.push_back(p.stats.record);
        return ids;
    }
};
} // namespace bianca
