#pragma once
#include "line.hpp"
#include "field_reader.hpp"
#include "rules.hpp"
#include "scene_bank.hpp"

namespace bianca::detail {
class LineReader {
    Memory m;
    unsigned cursor;
    static constexpr unsigned end = 0x2000000;
    bool page(Line &line, unsigned start, unsigned limit, Page key, unsigned count) const {
        if (!count || limit > end || start >= limit || cursor < start || cursor >= limit ||
            cursor - start > 65536 || limit - start > 65536)
            return false;
        // Between pages the native cursor points past the separator.
        // On the last page it rests on the first of the two zeroes.
        for (unsigned i = 0; i < count && start < limit; ++i) {
            auto text = m.string(start, std::min(4096u, limit - start), true);
            if (text.empty())
                return false;
            unsigned stop = start + unsigned(text.size());
            if (cursor == stop || (i + 1 < count && cursor == stop + 1)) {
                line.key = key;
                line.key.page = i;
                line.pages = count;
                line.script = text;
                return true;
            }
            if (stop >= cursor)
                return false;
            start = stop + 1;
        }
        return false;
    }
    // Translations can reorder the payload or point several IDs at one
    // string. Find its physical neighbors and require a unique identity.
    bool directory(Line &line, unsigned base, Source source) const {
        if (base < 0x480000 && !(source == Source::scenario && SceneBank::installed(m, base)))
            return false;
        if (base > end - 16 || m.word(base) != 0x4144534d ||
            m.word(base + 4) != 0x10000 || m.word(base + 12) != base + 16)
            return false;
        const auto count = m.word(base + 8);
        if (!count || count > 16384 || count > (end - base - 16) / 12)
            return false;
        auto address = [base](unsigned i) { return base + 16 + i * 12; };
        // A local translation only changes the text buffer. Keep the native
        // directory and page key for party reactions and dialogue history.
        if (cursor >= 0x80000 && cursor < 0xa0000) {
            unsigned at = cursor & ~1023u;
            unsigned row = m.word(at+8), length = m.word(at+12);
            if (m.word(at) != 0x31545854 || row < address(0) || row >= address(count) ||
                (row-address(0))%12 || m.word(row) != m.word(at+16) ||
                m.word(row+8) != m.word(at+4) || m.word(at+24) != at+32 ||
                m.word(row+4) != m.word(at+20) || length > 990)
                return false;
            return page(line, at+32, at+34+length, {source, m.word(row)}, m.bytes[row+4]);
        }
        if (cursor < base) return false;
        unsigned start = 0, limit = end, p = 0;
        for (unsigned i = 0; i < count; ++i) {
            const auto row = address(i), at = m.word(row + 8);
            if (at < address(count) || at >= end)
                continue;
            if (at > cursor) {
                limit = std::min(limit, at);
            } else if (at > start) {
                start = at;
                p = row;
            } else if (at == start) {
                p = 0;
            }
        }
        // A second entry can alias a suffix inside the previous
        // string. The end cursor alone cannot identify either entry.
        if (!p || (start > address(count) && m.bytes[start - 1]))
            return false;
        limit = std::min(limit, start + 65536);
        return page(line, start, limit, {source, m.word(p)}, m.bytes[p + 4]);
    }
    // Composed encounter and settlement notices have pages but no script ID.
    bool sequence(Line &line, unsigned start, unsigned limit, Page key) const {
        if (cursor < start || cursor >= limit || limit > end)
            return false;
        unsigned pos = start;
        for (unsigned count = 1; pos < limit && count <= 32; ++count) {
            auto text = m.string(pos, limit - pos, true);
            if (text.empty())
                return false;
            pos += unsigned(text.size()) + 1;
            if (pos == limit || !m.bytes[pos])
                return page(line, start, pos, key, count);
        }
        return false;
    }
    bool generated(Line &line) const {
        return m.word(0x743d98) == 0x743da0 && sequence(line, 0x743db8, 0x7441b8, {Source::generated, 0});
    }
    bool battle(Line &line) const {
        constexpr unsigned base = 0x762fc0, body = base + 1024;
        if (cursor < body || cursor >= body + 65536 || m.word(0x748370) != base || m.half(base) != 0)
            return false;
        // The pending text pointer can already refer to the next damage
        // message. Only the page cursor tracks the currently revealed line.
        auto offset = [&](unsigned i) { return body + m.half(base + 2 * i); };
        unsigned lo = 0, hi = 512;
        while (lo < hi) {
            unsigned mid = (lo + hi) / 2;
            if (offset(mid) <= cursor)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (!lo)
            return false;
        return sequence(line, offset(lo - 1), lo < 512 ? offset(lo) : body + 65536, {Source::battle, lo - 1});
    }
    // Names from a transferred adventure log can be in the donor's
    // language. Use this edition's fixed templates as a second source.
    // Never assign the default template name to a user-named character.
    static bool arabicShortName(std::string_view compact, std::string_view label) {
        // Only the short-name cells used by the roster. Compare in native
        // visual order, preserving the exact script bytes for presentation.
        if (compact.empty() || compact.size() % 2 || label.empty() || label.size() % 2)
            return false;
        auto take = [&](uint8_t code) {
            if (label.size() < 2 || uint8_t(label[0]) != 0xe4 || uint8_t(label[1]) != code)
                return false;
            label.remove_prefix(2);
            return true;
        };
        const auto width = compact.size();
        while (!compact.empty()) {
            bool edge = compact.size() == width;
            if (uint8_t(compact[0]) != 0xe4)
                return false;
            auto cell = uint8_t(compact[1]);
            compact.remove_prefix(2);
            switch (cell) {
            case 0xcf:
                if (!take(0xb5) || !take(0x51))
                    return false;
                break;
            case 0xd0:
                if (!take(0x4e) || !take(0x9d) || !take(0xa8))
                    return false;
                break;
            case 0xd1: // blank padding at the left edge
                if (!edge)
                    return false;
                break;
            case 0xd3:
                if (!take(0x4d) || !take(0x6d))
                    return false;
                break;
            case 0xd6:
                if (!take(0x4e) || !take(0x51))
                    return false;
                break;
            case 0xa8: // medial and final forms on the left edge
                if (!take(cell) && (!edge || !take(0xa7)))
                    return false;
                break;
            default:
                if (!take(cell))
                    return false;
            }
        }
        return label.empty();
    }
    bool templateName(const Identity &id, std::string_view name, std::string_view lang) const {
        const auto n = id.character;
        if (n != id.record || n == 0 || n == 6 || n == 7 || n >= 10)
            return false;
        const auto cp = m.word(0x7047b4);
        if (cp < 0x480000 || cp > end - Rules::peopleBytes || (cp & 3) || m.word(cp) != 0x41525043 ||
            m.word(cp + 4) != 32 || m.word(cp + 8) != Rules::peopleBytes || m.word(0x7047b8) != cp + 32 ||
            m.word(0x7047bc) != cp + Rules::peopleBytes)
            return false;
        auto p = cp + 32 + 160 * n;
        if (m.half(p) != n)
            return false;
        auto local = m.string(p + 4, 12, true);
        return local == name || (lang == "ar" && arabicShortName(local, name));
    }
    void speaker(Line &line, std::string_view lang, std::string_view scene) const {
        auto header = SpeakerHeader::read(line.script, lang, scene, line.key);
        line.voiceTag = header.tag;
        line.anonymous = header.anonymous;
        using Token = SpeakerHeader::Token;
        if (header.token != Token::none) {
            unsigned slot{};
            switch (header.token) {
            case Token::hero:
                slot = unsigned(Character::hero);
                break;
            case Token::son:
                slot = unsigned(Character::son);
                break;
            case Token::daughter:
                slot = unsigned(Character::daughter);
                break;
            case Token::spouse:
                switch (m.bytes[0x84ca80] & 6) {
                case 2:
                    slot = unsigned(Character::bianca);
                    break;
                case 4:
                    slot = unsigned(Character::flora);
                    break;
                default:
                    return;
                }
                break;
            case Token::sabrecat:
                slot = 10;
                break;
            default:
                return;
            }
            auto person = identity(m, slot);
            if (!person || person->name.empty())
                return;
            if (header.token == Token::sabrecat) {
                if (person->character != 16 && person->character != 17)
                    return;
            } else if (person->character != slot)
                return;
            line.speaker = {
                header.inferred ? Attribution::scenario : Attribution::placeholder, person->name, person, {}};
            return;
        }
        auto name = header.label;
        if (name.empty())
            return;
        line.speaker = {Attribution::label, name, {}, {}};
        std::optional<Identity> match;
        for (unsigned j = 0; j < 10; ++j) {
            auto id = identity(m, j);
            if (!id || (id->name != name && !templateName(*id, name, lang)))
                continue;
            if (match)
                return;
            match = id;
        }
        if (match) {
            line.speaker.member = match;
            line.speaker.basis = match->name == name ? Attribution::memberName : Attribution::templateName;
        }
    }
    void actors(Line &line, const View &v) const {
        Field field;
        if (!readField(m, v, field))
            return;
        if (auto *p = field.contact())
            line.contact = p->actor.index;
        if (!line.speaker.member) {
            if (line.anonymous && line.contact) {
                line.speaker.basis = Attribution::contact;
                line.speaker.actor = line.contact;
            }
            return;
        }
        // Prefer the roster across costume, leader and age changes.
        if (auto *p = field.member(line.speaker.member->record)) {
            if (p->attached)
                line.speaker.actor = p->actor.index;
            return;
        }
        // A scripted visitor need not have joined the party. Use the native
        // model table only as corroboration of a separately identified speaker.
        const auto id = line.speaker.member->character;
        if (id >= 10)
            return;
        auto model = m.half(0x6e5210 + id * 2);
        for (auto &p : field.actors()) {
            if (!p.attached || p.member || p.role == Role::stageObject || p.role == Role::transport ||
                baseAppearance(p.actor.model) != baseAppearance(model))
                continue;
            if (line.speaker.actor) {
                line.speaker.actor.reset();
                return;
            }
            line.speaker.actor = p.actor.index;
        }
    }

  public:
    explicit LineReader(Memory mem) : m(mem), cursor(m.word(0x745a64)) {}
    bool read(Line &out, const View &v, std::string_view lang) const {
        if (cursor >= end || v.message.text.empty())
            return false;
        if (!(v.scene == Scene::battle && (battle(out) || generated(out))) &&
            !directory(out, m.word(0x9a14e0), Source::system) &&
            !directory(out, m.word(0x9a14e4), Source::scenario))
            return false;
        out.stamp = v.stamp;
        if (out.key.source == Source::scenario || out.key.source == Source::system)
            speaker(out, cursor >= 0x80000 && cursor < 0xa0000 ? "en" : lang, v.map);
        // Before the childhood introduction the script deliberately omits
        // the name. Preserve that omission in the label and rendered text.
        if (v.map == "ma1f1" && out.anonymous && out.key.source == Source::scenario && out.key.page == 0 &&
            (out.key.message == 200 || out.key.message == 208 || out.key.message == 209 ||
             out.key.message == 212)) {
            auto person = identity(m, unsigned(Character::bianca));
            if (person && person->is(Character::bianca)) {
                out.speaker.basis = Attribution::scenario;
                out.speaker.member = person;
            }
        }
        if (v.scene == Scene::field)
            actors(out, v);
        return true;
    }
};
} // namespace bianca::detail
