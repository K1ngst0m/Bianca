// Linux QA only. Link identical probes to each player, never to a shipped binary.
// Count calls to operator new/new[] in linked simulation objects on this thread.
// C allocators, shared libraries and aligned allocations are outside this count.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace ps2 {
uint64_t frame_count();
}
namespace {
thread_local uint64_t allocations;
uint64_t now(clockid_t clock) {
    timespec t{};
    if (clock_gettime(clock, &t))
        std::abort();
    return uint64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}
struct Row {
    uint64_t tick, wall, cpu, alloc;
};
struct Costs {
    std::array<Row, 65536> rows;
    size_t count{};
    ~Costs() { flush(); }
    void flush() {
        const char *path = std::getenv("BIANCA_COST");
        if (!path)
            return;
        auto f = std::fopen(path, "wx");
        if (!f || count > rows.size())
            std::abort();
        std::fprintf(f, "tick,wall_ns,thread_ns,new_calls\n");
        for (size_t i = 1; i < count; ++i) {
            const auto &a = rows[i - 1], &b = rows[i];
            if (b.tick != a.tick + 1)
                continue;
            std::fprintf(f, "%llu,%llu,%llu,%llu\n", (unsigned long long)b.tick,
                         (unsigned long long)(b.wall - a.wall), (unsigned long long)(b.cpu - a.cpu),
                         (unsigned long long)(b.alloc - a.alloc));
        }
        count = 0;
        if (std::fclose(f))
            std::abort();
    }
};
Costs &capture() {
    static Costs costs;
    return costs;
}
} // namespace
extern "C" void flush_frame_costs() {
    capture().flush();
}
extern "C" void *__real__Znwm(size_t);
extern "C" void *__real__Znam(size_t);
extern "C" void *__wrap__Znwm(size_t n) {
    ++allocations;
    return __real__Znwm(n);
}
extern "C" void *__wrap__Znam(size_t n) {
    ++allocations;
    return __real__Znam(n);
}
extern "C" void __real__ZN3ps22ee4live10frame_tickEv();
extern "C" void __wrap__ZN3ps22ee4live10frame_tickEv() {
    __real__ZN3ps22ee4live10frame_tickEv();
    auto &costs = capture();
    const auto index = costs.count++;
    if (index < costs.rows.size())
        costs.rows[index] = {ps2::frame_count(), now(CLOCK_MONOTONIC_RAW), now(CLOCK_THREAD_CPUTIME_ID),
                             allocations};
}
