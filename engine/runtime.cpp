#include "runtime.hpp"
#include "guest_actor.hpp"
#include "item_table.hpp"

namespace bianca {
runtime::Port &runtime::port() {
    static Port instance;
    return instance;
}
void support(Rewards r) {
    if (!r.experience || !r.gold || r.experience > 8 || r.gold > 8)
        throw std::invalid_argument("Invalid reward multiplier");
    runtime::port().bonus = r;
}
void stage(std::shared_ptr<const LogDraft> next) {
    if (next && (!next->slot || next->slot > 42))
        throw std::invalid_argument("Invalid adventure log");
    std::lock_guard lock(runtime::port().draftLock);
    runtime::port().draft.swap(next);
}
void connect(Client *c) {
    runtime::port().attach(c);
}
} // namespace bianca

// A single translated unit registers its verified identity before boot.
// No user option can change edition mappings after preparation.
extern "C" bool dq5_program(const char *disc, const char *program) {
    bianca::runtime::port().open({disc, program});
    return true;
}

extern "C" void dq5_household(unsigned char *ram) {
    using namespace bianca::detail;
    if (auto begin = GuestActor::beginRoom) {
        Memory m{{ram, 0x2000000}};
        const auto image = m.word(GuestActor::program);
        if (image >= 0x480010 && image <= m.bytes.size() - 24)
            begin(ram, m.word(image + 20));
    }
}

extern "C" void dq5_merchant(unsigned char *ram, unsigned row) {
    bianca::detail::ItemTable::stock(ram, row);
}

extern "C" unsigned dq5_shop_cursor(unsigned char *ram, unsigned context, unsigned row) {
    return bianca::detail::ItemTable::scroll(ram, context, row);
}

extern "C" bool dq5_resident(unsigned char *ram, unsigned *args) {
    auto &actor = bianca::detail::guest;
    if (args)
        return actor.take({{ram, 0x2000000}}, args);
    actor.bound(ram);
    return false;
}
// Append private texture storage to this actor's single material allocation.
// Its lifetime and release follow the native actor, including snapshot loads.
extern "C" unsigned dq5_material(unsigned node) {
    auto &actor = bianca::detail::guest;
    if (!node || node != actor.node)
        return 0;
    actor.node = 0;
    return 0x4800;
}
