#pragma once
#include <string_view>

namespace bianca {
struct Condition {
    enum class Source { none, story, scene, stage, supplies };
    Source source{};
    std::string_view name;
    explicit constexpr operator bool() const { return source != Source::none; }
};

// Stable query names. The instruction's flow distinguishes a test that
// jumps from one that calls, returns, stops, or waits for the same fact.
constexpr Condition condition(unsigned opcode) {
    switch (opcode) {
    case 2:
    case 6:
    case 13:
    case 15:
    case 21:
    case 25:
        return {Condition::Source::story, "flag-set"};
    case 3:
    case 7:
    case 14:
    case 22:
    case 26:
        return {Condition::Source::story, "flag-clear"};
    case 35:
        return {Condition::Source::scene, "message-ready"};
    case 64:
        return {Condition::Source::scene, "resident-ready"};
    case 77:
        return {Condition::Source::scene, "route-finished"};
    case 117:
        return {Condition::Source::scene, "camera-idle"};
    case 136:
        return {Condition::Source::scene, "transition-clear"};
    case 149:
        return {Condition::Source::scene, "battle-start-ready"};
    case 185:
        return {Condition::Source::stage, "actor-task-ready"};
    case 290:
        return {Condition::Source::stage, "animation-position"};
    case 299:
        return {Condition::Source::scene, "windows-closed"};
    case 318:
        return {Condition::Source::scene, "track-finished"};
    case 346:
        return {Condition::Source::scene, "wait-input"};
    case 359:
        return {Condition::Source::stage, "actor-effect-finished"};
    case 362:
        return {Condition::Source::scene, "travel-ready"};
    case 375:
        return {Condition::Source::scene, "souvenir-menu-closed"};
    case 389:
        return {Condition::Source::scene, "souvenir-choice-ready"};
    case 403:
        return {Condition::Source::scene, "field-offset-zero"};
    case 420:
        return {Condition::Source::scene, "scene-sync"};
    case 23:
    case 24:
        return {Condition::Source::scene, "field-input"};
    case 27:
        return {Condition::Source::scene, "object-enabled"};
    case 28:
        return {Condition::Source::scene, "object-disabled"};
    case 34:
        return {Condition::Source::scene, "first-reply"};
    case 74:
        return {Condition::Source::scene, "inside"};
    case 93:
        return {Condition::Source::scene, "world-state-clear"};
    case 104:
    case 105:
        return {Condition::Source::scene, "camera-idle"};
    case 113:
        return {Condition::Source::scene, "focus-stopped"};
    case 115:
        return {Condition::Source::scene, "eye-stopped"};
    case 123:
        return {Condition::Source::scene, "time-phase"};
    case 124:
        return {Condition::Source::scene, "other-phase"};
    case 125:
        return {Condition::Source::scene, "search-absent"};
    case 126:
        return {Condition::Source::scene, "search-present"};
    case 207:
        return {Condition::Source::scene, "cue-finished"};
    case 217:
        return {Condition::Source::scene, "travel-mode-seven"};
    case 226:
        return {Condition::Source::scene, "variable"};
    case 235:
        return {Condition::Source::scene, "reaction-key"};
    case 250:
        return {Condition::Source::scene, "outside"};
    case 251:
        return {Condition::Source::scene, "destination-region"};
    case 274:
        return {Condition::Source::scene, "approaching-contact"};
    case 298:
        return {Condition::Source::scene, "named-contact"};
    case 304:
        return {Condition::Source::scene, "travel-mode"};
    case 367:
        return {Condition::Source::scene, "travel-override"};
    case 155:
        return {Condition::Source::stage, "motion-ready"};
    case 156:
        return {Condition::Source::stage, "primary-motion-ready"};
    case 166:
        return {Condition::Source::stage, "animation-ready"};
    case 175:
        return {Condition::Source::stage, "actor-inside"};
    case 178:
        return {Condition::Source::stage, "actors-touch"};
    case 243:
        return {Condition::Source::stage, "same-slot"};
    case 244:
        return {Condition::Source::stage, "different-slot"};
    case 192:
        return {Condition::Source::supplies, "has-item"};
    case 193:
        return {Condition::Source::supplies, "lacks-item"};
    case 194:
        return {Condition::Source::supplies, "carries"};
    case 195:
        return {Condition::Source::supplies, "not-carried"};
    case 212:
        return {Condition::Source::supplies, "health"};
    case 213:
        return {Condition::Source::supplies, "magic"};
    case 229:
        return {Condition::Source::supplies, "living-member"};
    case 245:
        return {Condition::Source::supplies, "party-size"};
    case 247:
        return {Condition::Source::supplies, "living-human"};
    case 249:
        return {Condition::Source::supplies, "member-present"};
    case 257:
        return {Condition::Source::supplies, "no-active-human-alive"};
    case 260:
        return {Condition::Source::supplies, "hero-pack-full"};
    case 287:
        return {Condition::Source::supplies, "missing-or-fallen"};
    case 288:
        return {Condition::Source::supplies, "active-casualty"};
    case 289:
        return {Condition::Source::supplies, "active-all-alive"};
    case 306:
        return {Condition::Source::supplies, "souvenir-count"};
    case 307:
        return {Condition::Source::supplies, "showcase"};
    case 308:
        return {Condition::Source::supplies, "basement-exhibit"};
    case 309:
        return {Condition::Source::supplies, "first-floor-exhibit"};
    case 310:
    case 311:
    case 351:
        return {Condition::Source::supplies, "visitor"};
    case 312:
        return {Condition::Source::supplies, "complete-display"};
    case 371:
        return {Condition::Source::supplies, "pack-full"};
    case 372:
        return {Condition::Source::supplies, "has-item-with-reserve"};
    case 379:
        return {Condition::Source::supplies, "accompanying"};
    case 390:
        return {Condition::Source::supplies, "collection-complete"};
    case 399:
        return {Condition::Source::supplies, "member-name"};
    case 405:
        return {Condition::Source::supplies, "active-monster-alive"};
    case 419:
        return {Condition::Source::supplies, "fallen-at-rank"};
    default:
        return {};
    }
}
} // namespace bianca
