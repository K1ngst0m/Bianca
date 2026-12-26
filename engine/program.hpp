#pragma once
#include "story.hpp"
#include "conditions.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <string>
#include <vector>

namespace bianca {
// All offsets refer to one scene's instruction stream. No guest pointers
// survive decoding. An entry names a script owner, not necessarily a speaker.
struct ScriptEntry {
    unsigned pc;
    std::optional<unsigned> object;
    unsigned channel; // scene selector, or the object's event selector
};
struct ScriptObject {
    enum class Kind { resident = 1, prop = 2 };
    unsigned definition, variant;
    Kind kind;
    std::array<float, 3> position, rotation, scale;
    bool property44{}; // Retain this descriptor bit independently of live enablement.
    std::string shape;
};

enum class FlagAccess { testSet, testClear, set, clear, toggle };
struct ScriptFlag {
    unsigned bank, bit;
    FlagAccess access;
    bool writes() const { return access != FlagAccess::testSet && access != FlagAccess::testClear; }
    // Update a copied bank for a script preview. Memory owned by the game
    // is never addressed by a Story.
    bool apply(Story &copy) const {
        auto value = copy.bit(bank, bit, copy.active);
        if (!value || !writes())
            return false;
        auto &byte = copy.banks[Story::offsets[bank] + (bank == 1 ? copy.active * 16 : 0) + bit / 8];
        auto mask = uint8_t(1u << (bit % 8));
        if (access == FlagAccess::toggle)
            byte ^= mask;
        else if (access == FlagAccess::set)
            byte |= mask;
        else
            byte &= uint8_t(~mask);
        return true;
    }
    std::optional<bool> matches(const Story &s) const {
        if (writes())
            return {};
        auto value = s.bit(bank, bit, s.active);
        if (!value)
            return {};
        return *value == (access == FlagAccess::testSet);
    }
};

enum class Flow {
    advance,
    stop,
    jump,
    call,
    resume,
    branch,
    callIf,
    resumeIf,
    stopIf,
    waitUntil,
    jumpWhen,
    choice
};
constexpr std::optional<bool> scriptCompare(int32_t a, unsigned op, int32_t b) {
    switch (op) {
    case 0:
        return a > b;
    case 1:
        return a >= b;
    case 2:
        return a < b;
    case 3:
        return a <= b;
    case 4:
        return a == b;
    default:
        return {};
    }
}
// The upper bits select an address space. In particular, 0 means object
// zero, while a formation reference with index zero means the leader.
struct Subject {
    enum class Kind { object, definition, formation, appearance, fieldSlot };
    Kind kind;
    unsigned id;
    static constexpr Subject decode(uint16_t word) { return {Kind(word >> 14), unsigned(word & 0x3fff)}; }
};

struct ActorVariant {
    bool fixedFacing{}, manualLook{};
    std::optional<bool> animationGate;
};
struct ObjectEvent {
    enum class Kind { enabled, disabled, enable, disable, place, relative, variant };
    Kind kind;
    unsigned object;
    unsigned mode{};
    std::optional<Subject> origin{};
    std::array<float, 3> position{}; // Offset for relative placement.
    // A variant enables the object and changes the actor controls together.
    // The last two modes leave the existing animation permission untouched.
    std::optional<ActorVariant> controls() const {
        if (kind != Kind::variant || mode >= 12)
            return {};
        if (mode < 8)
            return ActorVariant{mode < 4, bool(mode & 2), !(mode & 1)};
        return ActorVariant{false, !(mode & 1), mode < 10 ? std::optional(false) : std::nullopt};
    }
    bool writes() const { return kind != Kind::enabled && kind != Kind::disabled; }
    bool enabled() const { return kind != Kind::disable && kind != Kind::disabled; }
};

struct Variable {
    enum class Kind {
        assign,
        add,
        compare,
        living,
        appraisal,
        sceneValue,
        turns,
        message,
        note,
        extraNote,
        complete
    };
    Kind kind;
    unsigned index;
    int32_t operand{};
    unsigned mode{};
    bool writes() const { return kind != Kind::compare && kind != Kind::message; }
    std::optional<bool> test(int32_t current) const {
        if (kind == Kind::compare)
            return scriptCompare(current, mode, operand);
        return {};
    }
    // Runtime inputs (party, battle result, player selection) supersede
    // the previous value even when an offline search cannot compute them.
    std::optional<int32_t> after(std::optional<int32_t> current) const {
        if (!writes())
            return current;
        if (kind == Kind::assign)
            return operand;
        if (kind == Kind::add && current)
            return std::bit_cast<int32_t>(uint32_t(*current) + uint32_t(operand));
        return {};
    }
};

struct Instruction {
    unsigned pc{}, next{}, opcode{};
    Flow flow{};
    std::optional<unsigned> target;
    // The field script format uses unaligned, little-endian operands.
    // b/h/w are integers, f is binary32 and s indexes the owned literal.
    std::string_view format;
    std::array<uint32_t, 14> operands{};
    std::string literal;
    constexpr Condition predicate() const { return condition(opcode); }
    std::optional<ObjectEvent> objectEvent() const {
        using K = ObjectEvent::Kind;
        unsigned id = operands[0] & 4095;
        switch (opcode) {
        case 27:
            return ObjectEvent{K::enabled, id};
        case 28:
            return ObjectEvent{K::disabled, id};
        case 32:
            return ObjectEvent{K::enable, id};
        case 56:
            return ObjectEvent{K::disable, id};
        case 69:
            return ObjectEvent{K::variant, id, operands[1]};
        case 29:
        case 39: {
            bool relative = opcode == 39;
            ObjectEvent e{relative ? K::relative : K::place, id};
            if (relative)
                e.origin = Subject::decode(uint16_t(operands[1]));
            for (unsigned n = 0; n < 3; ++n) {
                auto x = scalar(n + 1 + unsigned(relative));
                if (!x || !std::isfinite(*x))
                    return {};
                e.position[n] = *x;
            }
            return e;
        }
        default:
            return {};
        }
    }
    // Selection returns up to three results. All other forms use slot zero.
    std::optional<Variable> variable(unsigned slot = 0) const {
        using K = Variable::Kind;
        if (slot >= (opcode == 389 ? 3u : 1u))
            return {};
        unsigned id = opcode == 313 ? 34u : operands[slot];
        if (id >= 64)
            return {};
        switch (opcode) {
        case 220:
            return Variable{K::assign, id, std::bit_cast<int32_t>(operands[1])};
        case 221:
            return Variable{K::add, id, 1};
        case 223:
            return Variable{K::add, id, std::bit_cast<int32_t>(operands[1])};
        case 226:
            return Variable{K::compare, id, std::bit_cast<int32_t>(operands[2]), operands[1]};
        case 313:
            return Variable{K::appraisal, id};
        case 377:
            return Variable{K::living, id, 0, operands[1]};
        case 380:
            return Variable{K::sceneValue, id};
        case 384:
            return Variable{K::turns, id};
        case 387:
            return Variable{K::message, id};
        case 389:
            return Variable{slot == 0 ? K::note : slot == 1 ? K::extraNote : K::complete, id};
        default:
            return {};
        }
    }
    std::optional<ScriptFlag> flag() const {
        FlagAccess access;
        switch (opcode) {
        case 9:
            access = FlagAccess::set;
            break;
        case 10:
            access = FlagAccess::clear;
            break;
        case 11:
            access = FlagAccess::toggle;
            break;
        case 2:
        case 6:
        case 13:
        case 15:
        case 21:
        case 25:
            access = FlagAccess::testSet;
            break;
        case 3:
        case 7:
        case 14:
        case 22:
        case 26:
            access = FlagAccess::testClear;
            break;
        default:
            return {};
        }
        return ScriptFlag{operands[0], operands[1], access};
    }
    std::optional<unsigned> battle() const {
        if (opcode == 149)
            return operands[0];
        return {};
    }
    std::optional<uint32_t> message() const {
        if (opcode == 33)
            return operands[0];
        return {};
    }
    std::optional<float> scalar(size_t index) const {
        if (index >= operands.size() || index >= format.size() || format[index] != 'f')
            return {};
        // The field VM first converts the signed word to binary32 and
        // back, truncating toward zero. Only then is it read as a float.
        // Keep the original bits in operands for provenance.
        const uint32_t bits = operands[index];
        if ((bits & 0x7f800000u) == 0x7f800000u)
            return {};
        const bool negative = bits >> 31;
        const auto magnitude = negative ? 0u - bits : bits;
        auto width = std::bit_width(magnitude);
        auto value = width > 24 ? (magnitude & (~0u << (width - 24))) : magnitude;
        return std::bit_cast<float>(negative ? 0u - value : value);
    }
};

namespace detail {
struct ScriptReader;
// Only forms present in the four supported field libraries. '?' is
// deliberately unsupported. '-' takes no operands. Each row covers ten IDs.
inline std::string_view fieldOperands(unsigned op) {
    static constexpr std::string_view rows[]{"- h bhw bhw w w bhw bhw - bh",
                                             "bh bh ? bh bh bhw ? ? ? ?",
                                             "? bh bh bw bw bh bh hw hw hfff",
                                             "? ? h w w - - bbb s hhfff",
                                             "h hfff hh h hfffhh hfff h h hf h",
                                             "h hf hb hff h h h h h hf",
                                             "h hb h bhfffhh h hf hff hfh hhhb hh",
                                             "fff - fff - ffffffw - - - - -",
                                             "fffs - - - - - - fff ? ?",
                                             "- - ? w h h ? ? h ?",
                                             "- h hh hbh w w hhfffb hfffb hhfffb hfffb",
                                             "hhb hffffffb ? w ? w hbh - b hh",
                                             "sfffbb h sb bw bw fffw fffw ? fffb -",
                                             "hbhh ? hbhhbh hhfff h hhfffh - fff - b",
                                             "? ? ? ? ? b h h h h",
                                             "? ? ? ? hf h h hf h h",
                                             "hb hh hbb h hh h h hf h ?",
                                             "hff hf h h h hffffffw ? h hhfw ?",
                                             "hff hb hh hb hbb h hh b ? ?",
                                             "hbhh hbhh hw hw hhw hhw hh h h -",
                                             "bb bfffffffffhb b bh bb bbbh b bw b s",
                                             "w - hbw hbw hbb - hb w ? bbb",
                                             "hw h ? hw ? ? hbww h hbhhbh hbw",
                                             "hbb hbb hb s s hw hh hh - -",
                                             "h bfff - hhw hhw bbbw ? w - hbw",
                                             "ffffffw sw ? ? sfff - ? w h -",
                                             "w hh b b b - - - b b",
                                             "bhbbb bh ffffffffffffb - sw ? fffb b b fff",
                                             "fff h h h hhb b ? hbw w w",
                                             "hh fffh hb hbf h hh fff fffb sw -",
                                             "ff bbfff hhfffb fff bw - hw hw w w",
                                             "w w w - b bhhh h b b ?",
                                             "h h b b - h f - ? hf",
                                             "sfffbb ? bb hbbh hf - b b bs bh",
                                             "hh hw hhh - - hh bb hb ? hf",
                                             "hh w b bh hb hb hhhhh b hhf h",
                                             "hb - - hhhfff h b ? w hffffh ?",
                                             "hf hw hw hb - - b hb ? bhbw",
                                             "h bb b b h b hfffhhbb h - hhh",
                                             "w hh hb h hh bh hfffs hhhhfff bf hsw",
                                             "bhfff hhfff - - hffffff w hhh hb hffffhh s",
                                             "bb hb h b h ? bffffhh h hfffhhbb bw",
                                             "-"};
    if (op > 420)
        return "?";
    auto row = rows[op / 10];
    for (unsigned j = 0; j < op % 10; ++j)
        row.remove_prefix(row.find(' ') + 1);
    return row.substr(0, row.find(' '));
}
inline Flow fieldFlow(unsigned op, std::string_view format) {
    switch (op) {
    case 0:
        return Flow::stop;
    case 4:
        return Flow::jump;
    case 5:
        return Flow::call;
    case 6:
    case 7:
        return Flow::callIf;
    case 8:
        return Flow::resume;
    case 13:
    case 14:
        return Flow::resumeIf;
    case 15:
    case 24:
    case 105:
    case 113:
    case 115:
        return Flow::jumpWhen;
    case 21:
    case 22:
        return Flow::stopIf;
    case 25:
    case 26:
    case 35:
    case 64:
    case 77:
    case 117:
    case 136:
    case 149:
    case 185:
    case 290:
    case 299:
    case 318:
    case 346:
    case 359:
    case 362:
    case 375:
    case 389:
    case 403:
    case 420:
    case 155:
    case 156:
    case 166:
        return Flow::waitUntil;
    case 34:
        return Flow::choice;
    case 33:
    case 210:
    case 220:
    case 223:
    case 341:
        return Flow::advance;
    default:
        return format.ends_with('w') ? Flow::branch : Flow::advance;
    }
}
} // namespace detail

class Program {
    std::vector<ScriptEntry> roots;
    std::vector<ScriptObject> objects_;
    std::vector<Instruction> code;
    struct Input {
        std::span<const uint8_t> data;
        unsigned base;
        unsigned read(unsigned pos, unsigned size = 4) const {
            unsigned v = 0;
            for (unsigned i = 0; i < size; ++i)
                v |= unsigned(data[pos + i]) << (8 * i);
            return v;
        }
        unsigned offset(unsigned pos) const {
            auto raw = read(pos);
            return raw && raw > base ? raw - base : raw ? UINT32_MAX : 0;
        }
        bool text(unsigned &p, unsigned end, std::string &s) const {
            auto start = p;
            while (p < end && data[p] && p - start < 64)
                ++p;
            if (p == end || data[p])
                return false;
            s.assign(reinterpret_cast<const char *>(data.data() + start), p - start);
            ++p;
            return true;
        }
    };
    bool decode(Input in, unsigned start, unsigned end) {
        unsigned p = start;
        while (end - p >= 2) {
            auto &step = code.emplace_back();
            step.pc = p - start;
            step.opcode = in.read(p, 2);
            p += 2;
            auto fmt = detail::fieldOperands(step.opcode);
            if (fmt == "?")
                return false;
            if (fmt == "-")
                fmt = {};
            // A placement can consume an extension marker and a trailing scalar.
            if (step.opcode == 201 && end - p >= 42 && in.read(p + 40, 2) == 143)
                fmt = "bfffffffffhbhf";
            if (fmt.size() > step.operands.size())
                return false;
            step.format = fmt;
            step.flow = detail::fieldFlow(step.opcode, fmt);
            for (unsigned i = 0; i < fmt.size(); ++i) {
                if (fmt[i] == 's') {
                    if (!in.text(p, end, step.literal))
                        return false;
                } else {
                    unsigned width = fmt[i] == 'b' ? 1 : fmt[i] == 'h' ? 2 : 4;
                    if (end - p < width)
                        return false;
                    step.operands[i] = in.read(p, width);
                    p += width;
                }
            }
            if (step.flow != Flow::advance && fmt.ends_with('w'))
                step.target = step.operands[fmt.size() - 1];
            if (auto f = step.flag(); f) {
                if (f->bank > 2 || f->bit >= (f->bank ? 128u : 10240u))
                    return false;
            }
            step.next = p - start;
        }
        if (p < end && in.data[p])
            return false;
        for (const auto &entry : roots)
            if (!at(entry.pc))
                return false;
        for (const auto &step : code)
            if (step.target && !at(*step.target))
                return false;
        return true;
    }
    bool parse(Input in) {
        auto end = in.data.size();
        if (end < 288 || end > 65536 ||
            std::string_view(reinterpret_cast<const char *>(in.data.data()), 16) !=
                std::string_view("dqcastdat_00004\0", 16))
            return false;
        auto n = in.read(16), start = in.offset(20);
        if (n > 320 || 288 + n * 64 > end || start > end || (start && start < 288 + n * 64))
            return false;
        for (unsigned i = 0; i < 64; ++i) {
            unsigned pc = in.read(32 + 4 * i);
            if (pc != UINT32_MAX)
                roots.push_back({pc, {}, i});
        }
        unsigned bound = end;
        for (unsigned i = 0; i < n; ++i) {
            auto p = 288 + 64 * i;
            auto kind = in.read(p + 6, 2), initial = in.read(p + 44);
            if ((kind != 1 && kind != 2) || initial > 1)
                return false;
            auto &object = objects_.emplace_back();
            object.definition = in.read(p);
            object.variant = in.read(p + 4, 2);
            object.kind = ScriptObject::Kind(kind);
            object.property44 = initial;
            auto cursor = p + 8;
            for (auto *triplet : {&object.position, &object.rotation, &object.scale}) {
                for (float &v : *triplet) {
                    v = std::bit_cast<float>(in.read(cursor));
                    if (!std::isfinite(v))
                        return false;
                    cursor += 4;
                }
            }
            if (unsigned at = in.offset(p + 52)) {
                if (at < (start ? start : 288 + n * 64) || at > end - 96 || in.read(at) != 0x2a54412a)
                    return false;
                bound = std::min(bound, at);
                auto q = at + 8;
                if (!in.text(q, at + 24, object.shape))
                    return false;
            }
            unsigned count = in.read(p + 56), list = in.offset(p + 60);
            if (!count && !list)
                continue;
            if (!count || count > 2 || list < 288 + n * 64 || list > start || count * 8 > start - list)
                return false;
            for (unsigned j = 0; j < count; ++j, list += 8) {
                auto channel = in.read(list);
                if (channel > 3)
                    return false;
                roots.push_back({in.read(list + 4), i, channel});
            }
        }
        if (roots.empty())
            return !start || start == bound;
        return start && decode(in, start, bound);
    }
    friend struct detail::ScriptReader;
    bool loadBody(std::span<const uint8_t> data, unsigned base) {
        *this = {};
        if (parse({data, base}))
            return true;
        *this = {};
        return false;
    }

  public:
    bool load(std::span<const uint8_t> acst) {
        *this = {};
        if (acst.size() < 16 || Input{acst, 0}.read(0) != 0x54534341)
            return false;
        unsigned n = Input{acst, 0}.read(12);
        return n <= acst.size() - 16 && loadBody(acst.subspan(16, n), 0);
    }
    std::span<const Instruction> instructions() const { return code; }
    std::span<const ScriptEntry> entries() const { return roots; }
    std::span<const ScriptObject> objects() const { return objects_; }
    const Instruction *at(unsigned pc) const {
        auto i = std::lower_bound(code.begin(), code.end(), pc,
                                  [](const Instruction &s, unsigned p) { return s.pc < p; });
        return i != code.end() && i->pc == pc ? &*i : nullptr;
    }
    // Conservative control flow within a scene. A call can enter its
    // subroutine and may resume at the following instruction. Follow both
    // sides of a guard, never walk into the next root after a stop or return.
    template <typename Visitor> bool visit(unsigned pc, Visitor visitInstruction) const {
        if (!at(pc))
            return false;
        std::vector<bool> seen(code.size());
        std::vector<unsigned> pending{pc};
        while (!pending.empty()) {
            auto current = pending.back();
            pending.pop_back();
            auto *i = at(current);
            if (!i || seen[i - code.data()])
                continue;
            seen[i - code.data()] = true;
            visitInstruction(*i);
            if (i->target)
                pending.push_back(*i->target);
            if (i->flow != Flow::stop && i->flow != Flow::resume && i->flow != Flow::jump &&
                i->flow != Flow::jumpWhen)
                pending.push_back(i->next);
        }
        return true;
    }
    const ScriptEntry *entry(unsigned pc) const {
        const ScriptEntry *found = nullptr;
        for (const auto &r : roots)
            if (r.pc == pc) {
                if (found)
                    return nullptr;
                found = &r;
            }
        return found;
    }
};
} // namespace bianca
