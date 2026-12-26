#pragma once
#include "program.hpp"
#include <set>
#include <tuple>

namespace bianca {
// A witness explains one possible way to reach an instruction. The
// conditions belong to the steps where they occur. They are not a list
// of prerequisites to test together at the start of the scene.
struct Branch {
    unsigned pc;
    std::optional<bool> taken;
};
struct RouteSearch {
    enum class Result { found, noMatch, invalid, limit };
    Result result = Result::invalid;
    std::vector<Branch> steps;

    // Find a shortest structural path, keeping return sites on the stack.
    // A bounded search cannot turn recursion or a budget cap into proof of
    // absence. No game state is read or modified by a search.
    static RouteSearch find(const Program &program, unsigned from, unsigned to, size_t budget = 65536) {
        if (!program.at(from) || !program.at(to))
            return {};
        struct State {
            unsigned pc;
            std::vector<unsigned> calls;
            std::vector<std::pair<unsigned, bool>> flags{};
            std::vector<std::pair<unsigned, int32_t>> values{};
            bool apply(const Instruction &i, std::optional<bool> taken) {
                for (unsigned slot = 0; auto reg = i.variable(slot); ++slot) {
                    auto it =
                        std::lower_bound(values.begin(), values.end(), std::pair{reg->index, INT32_MIN});
                    bool known = it != values.end() && it->first == reg->index;
                    std::optional<int32_t> value;
                    if (known)
                        value = it->second;
                    if (reg->kind == Variable::Kind::compare) {
                        if (value) {
                            if (auto result = reg->test(*value))
                                return result == taken;
                        }
                        if (taken != true || reg->mode != 4)
                            return true;
                        value = reg->operand;
                    } else
                        value = reg->after(value);
                    if (known) {
                        if (value)
                            it->second = *value;
                        else
                            values.erase(it);
                    } else if (value)
                        values.emplace(it, reg->index, *value);
                }
                auto f = i.flag();
                if (auto e = i.objectEvent()) {
                    // Reserve a separate key range after all eight flag banks.
                    auto access = e->writes() ? (e->enabled() ? FlagAccess::set : FlagAccess::clear)
                                              : (e->enabled() ? FlagAccess::testSet : FlagAccess::testClear);
                    f = ScriptFlag{8, e->object, access};
                }
                if (!f)
                    return true;
                unsigned key = f->bank * 10240 + f->bit;
                auto it = std::lower_bound(flags.begin(), flags.end(), std::pair{key, false});
                bool known = it != flags.end() && it->first == key;
                if (f->access == FlagAccess::toggle) {
                    if (known)
                        it->second = !it->second;
                    return true;
                }
                bool value = f->access == FlagAccess::set;
                if (!f->writes()) {
                    if (!taken)
                        return false;
                    value = *taken == (f->access == FlagAccess::testSet);
                    // A wait can observe a new value from another fiber.
                    if (known && i.flow != Flow::waitUntil && i.flow != Flow::jumpWhen)
                        return it->second == value;
                }
                if (known)
                    it->second = value;
                else
                    flags.emplace(it, key, value);
                return true;
            }
            bool operator<(const State &rhs) const {
                return std::tie(pc, calls, flags, values) <
                       std::tie(rhs.pc, rhs.calls, rhs.flags, rhs.values);
            }
        };
        using Index = std::set<State>;
        struct Node {
            const State *state;
            size_t previous;
            std::optional<bool> taken;
        };
        Index seen;
        std::vector<Node> nodes;
        bool limited = false;
        size_t facts = 0;
        auto add = [&](State state, size_t prev, std::optional<bool> taken = {}) {
            if (!nodes.empty()) {
                auto &origin = *nodes[prev].state;
                state.flags = origin.flags;
                state.values = origin.values;
                if (!state.apply(*program.at(origin.pc), taken))
                    return;
            }
            if (!program.at(state.pc) || seen.contains(state))
                return;
            if (nodes.size() >= budget || state.calls.size() > 11 ||
                (facts += state.flags.size() + state.values.size()) > 1024 * 1024) {
                limited = true;
                return;
            }
            auto it = seen.emplace(std::move(state)).first;
            nodes.push_back({&*it, prev, taken});
        };
        add({from, {}}, 0);
        for (size_t n = 0; n < nodes.size(); ++n) {
            auto &cur = *nodes[n].state;
            if (cur.pc == to) {
                RouteSearch out{Result::found, {{to, {}}}};
                while (n) {
                    auto &link = nodes[n];
                    n = link.previous;
                    out.steps.push_back({nodes[n].state->pc, link.taken});
                }
                std::reverse(out.steps.begin(), out.steps.end());
                return out;
            }
            auto &i = *program.at(cur.pc);
            auto next = [&](std::optional<bool> taken = {}) { add({i.next, cur.calls}, n, taken); };
            auto jump = [&](std::optional<bool> taken = {}) {
                if (i.target)
                    add({*i.target, cur.calls}, n, taken);
            };
            auto call = [&](std::optional<bool> taken = {}) {
                if (!i.target)
                    return;
                State sub{*i.target, cur.calls};
                sub.calls.push_back(i.next);
                add(std::move(sub), n, taken);
            };
            auto resume = [&](std::optional<bool> taken = {}) {
                if (cur.calls.empty())
                    return;
                State parent{cur.calls.back(), cur.calls};
                parent.calls.pop_back();
                add(std::move(parent), n, taken);
            };
            switch (i.flow) {
            case Flow::advance:
                next();
                break;
            case Flow::stop:
                break;
            case Flow::jump:
                jump();
                break;
            case Flow::call:
                call();
                break;
            case Flow::resume:
                resume();
                break;
            case Flow::branch:
            case Flow::choice:
                jump(true);
                next(false);
                break;
            case Flow::callIf:
                call(true);
                next(false);
                break;
            case Flow::resumeIf:
                resume(true);
                next(false);
                break;
            case Flow::stopIf:
                next(false);
                break;
            case Flow::waitUntil:
                next(true);
                break;
            case Flow::jumpWhen:
                jump(true);
                break;
            }
        }
        return {limited ? Result::limit : Result::noMatch, {}};
    }
};
} // namespace bianca
