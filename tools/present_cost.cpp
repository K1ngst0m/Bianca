// Linux measurement builds only. Report CPU-side display handoff boundaries,
// including repeated presents. This cannot time scanout or GPU execution.
#ifdef BIANCA_MEASURE_SDL
#include <SDL2/SDL.h>
#else
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>
#endif
#include <array>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace {
uint64_t stamp() {
    timespec now{};
    if (clock_gettime(CLOCK_MONOTONIC_RAW, &now))
        std::abort();
    return uint64_t(now.tv_sec) * 1000000000 + now.tv_nsec;
}
const auto start = stamp();
struct Samples {
    struct Row {
        uint64_t enter, exit;
        int status;
    };
    std::array<Row, 65536> rows;
    size_t count = 0;
    ~Samples() { flush(); }
    void flush() {
        const char *path = std::getenv("BIANCA_PRESENT_COST");
        if (!path)
            return;
        auto *f = std::fopen(path, "wx");
        if (!f || count > rows.size())
            std::abort();
        std::fprintf(f, "begin_ns,end_ns,status\n");
        for (size_t i = 0; i < count; i++)
            std::fprintf(f, "%llu,%llu,%d\n", (unsigned long long)(rows[i].enter - start),
                         (unsigned long long)(rows[i].exit - start), rows[i].status);
        if (std::fclose(f))
            std::abort();
    }
};
Samples &capture() {
    static Samples samples;
    return samples;
}
} // namespace
#ifdef BIANCA_MEASURE_SDL
extern "C" decltype(SDL_RenderPresent) __real_SDL_RenderPresent;
extern "C" void __wrap_SDL_RenderPresent(SDL_Renderer *renderer) {
    auto &samples = capture();
    if (!samples.count) {
        SDL_RendererInfo info{};
        if (SDL_GetRendererInfo(renderer, &info) || !(info.flags & SDL_RENDERER_SOFTWARE))
            std::abort();
        std::fprintf(stderr, "[timer] SDL renderer %s\n", info.name);
    }
    const auto t = stamp();
    __real_SDL_RenderPresent(renderer);
    size_t i = samples.count++;
    // SDL2 returns void. This records a completed call, not a scanout.
    if (i < samples.rows.size())
        samples.rows[i] = {t, stamp(), 1};
}
#else
extern "C" decltype(wgpuSurfacePresent) __real_wgpuSurfacePresent;
extern "C" WGPUStatus __wrap_wgpuSurfacePresent(WGPUSurface surface) {
    // Measurement uses one window with PS2_GPU_SUBMIT_THREAD=0.
    auto &samples = capture();
    const auto t = stamp();
    const auto status = __real_wgpuSurfacePresent(surface);
    size_t i = samples.count++;
    if (i < samples.rows.size())
        samples.rows[i] = {t, stamp(), int(status)};
    return status;
}
#endif

// The window host calls _Exit after its worker threads have joined.
extern "C" void flush_frame_costs();
extern "C" [[noreturn]] void __real__Exit(int);
extern "C" [[noreturn]] void __wrap__Exit(int result) {
    flush_frame_costs();
    capture().flush();
    __real__Exit(result);
}

#ifndef BIANCA_MEASURE_SDL
extern "C" decltype(wgpuDeviceGetQueue) __real_wgpuDeviceGetQueue;
extern "C" WGPUQueue __wrap_wgpuDeviceGetQueue(WGPUDevice device) {
    auto queue = __real_wgpuDeviceGetQueue(device);
    if (queue)
        std::fprintf(stderr, "[timer] GPU timestamp period %.9g ns\n", wgpuQueueGetTimestampPeriod(queue));
    return queue;
}
#endif
