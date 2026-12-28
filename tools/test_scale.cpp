// c++ -std=c++20 -pthread tools/test_scale.cpp -o test_scale
// Hold the compiler at a known point to test a rapid change of direction.
#include <atomic>
#include <cassert>
#include <cstdio>
#include <functional>
#include <thread>
#include <utility>

using WGPUComputePipeline = int *;
using WGPUShaderModule = int *;
enum { kRaster, kPipelines };
static int handles[5], releases[5];
static unsigned g_scale = 1, requested = 1;
static WGPUComputePipeline g_pipelines[kPipelines]{&handles[1]}, g_raster_mip, g_raster_strips, g_raster_strips_mip;
static std::atomic<bool> g_raster_mip_ready{false};
namespace ps2 {
void set_video_scale(unsigned scale) { requested = scale; }
}
void wgpuComputePipelineRelease(int *handle) { ++releases[handle - handles]; }
void wgpuShaderModuleRelease(int *) {}
#include "../shaders/scale.hpp"

int main() {
    std::atomic<bool> gate{false};
    int builds[5]{};
    {
        ScaleVariants cache;
        cache.compile = [&](ScalePrograms &out, unsigned factor) {
            ++builds[factor];
            while (!gate.load()) std::this_thread::yield();
            out.plain[kRaster] = &handles[factor];
            return factor != 4;
        };
        auto wait = [&] { while (!cache.done.load()) std::this_thread::yield(); };
        auto select = [&](unsigned scale) {
            assert(cache.available(scale));
            cache.activate(g_scale, scale);
            g_scale = scale;
            assert(g_pipelines[kRaster] == &handles[scale]);
        };

        assert(!cache.available(2));
        assert(!cache.available(3));
        gate = true;
        wait();
        assert(!cache.available(3)); // Starts 3, never activates stale 2.
        wait();
        assert(!cache.available(3)); // Startup mip pipeline still in flight.
        assert(g_pipelines[kRaster] == &handles[1]);
        g_raster_mip_ready = true;
        select(3);
        select(2);
        select(1);
        select(3);
        requested = 4;
        assert(!cache.available(4));
        wait();
        assert(!cache.available(4));
        assert(requested == 3 && g_pipelines[kRaster] == &handles[3]);
    }
    assert(!builds[1] && builds[2] == 1 && builds[3] == 1 && builds[4] == 1);
    assert(releases[1] == 1 && releases[2] == 1 && !releases[3] && releases[4] == 1);
}
