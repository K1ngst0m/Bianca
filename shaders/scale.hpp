// Included beside compile_pipelines in the GPU implementation. Only the render
// thread publishes handles. The worker owns one inactive set until joined.
namespace {
struct ScalePrograms {
    WGPUComputePipeline plain[kPipelines]{}, mip{}, strips{}, stripsMip{};
    bool failed = false;

    void swapActive() {
        std::swap(plain, g_pipelines);
        std::swap(mip, g_raster_mip);
        std::swap(strips, g_raster_strips);
        std::swap(stripsMip, g_raster_strips_mip);
    }
    ~ScalePrograms() {
        for (auto p : plain) if (p) wgpuComputePipelineRelease(p);
        for (auto p : {mip, strips, stripsMip}) if (p) wgpuComputePipelineRelease(p);
    }
};

struct ScaleVariants {
    ScalePrograms programs[5]; // 1..4, active slot is empty
    std::function<bool(ScalePrograms &, unsigned)> compile;
    WGPUShaderModule module{};
    std::thread worker;
    std::atomic<bool> done{false};
    unsigned pending = 0;

    ~ScaleVariants() {
        if (worker.joinable()) worker.join();
        if (module) wgpuShaderModuleRelease(module);
    }

    // Poll from presentation, so changing direction or leaving the menu
    // never waits for an obsolete scale and never applies a stale request.
    bool available(unsigned wanted) {
        if (pending && done.load(std::memory_order_acquire)) {
            worker.join();
            pending = 0;
        }
        if (pending == wanted) return false;
        auto &dest = programs[wanted];
        if (dest.failed) {
            std::fprintf(stderr, "[gpu] could not prepare %ux, keeping %ux\n", wanted, g_scale);
            ps2::set_video_scale(g_scale);
            return false;
        }
        if (dest.plain[kRaster]) return g_raster_mip_ready.load(std::memory_order_acquire);
        if (pending) return false;
        done.store(false, std::memory_order_relaxed);
        pending = wanted;
        try {
            worker = std::thread([this, wanted] {
                auto &out = programs[wanted];
                out.failed = !compile(out, wanted);
                done.store(true, std::memory_order_release);
            });
        } catch (const std::system_error &) {
            pending = 0;
            dest.failed = true;
        }
        return false;
    }

    void activate(unsigned previous, unsigned next) {
        programs[previous].swapActive();
        programs[next].swapActive();
    }
};
ScaleVariants variants;
}
