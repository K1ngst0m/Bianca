// Included inside the native GPU implementation. All passes use the existing
// device, queue and command encoder. No GPU readback in the playback path.
namespace crt {
using U = std::uint32_t;
using Path = std::filesystem::path;
constexpr const char *names[] = {"hyllian", "zfast-crt", "crt-beans-fast-rgb", "crt-beans-rgb", "crt-guest-advanced"};
constexpr unsigned counts[] = {0, 1, 3, 11, 12};

template<class T, auto release> struct Handle {
    T ptr = nullptr;
    Handle() = default;
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    ~Handle() { reset(); }
    void reset(T p = nullptr) { if (ptr) release(ptr); ptr = p; }
    operator T() const { return ptr; }
};

using View = Handle<WGPUTextureView, wgpuTextureViewRelease>;
using Group = Handle<WGPUBindGroup, wgpuBindGroupRelease>;
using Pipeline = Handle<WGPURenderPipeline, wgpuRenderPipelineRelease>;
using Module = Handle<WGPUShaderModule, wgpuShaderModuleRelease>;

void require(bool ok) {
    if (!ok) throw std::runtime_error("invalid CRT chain data");
}

std::vector<U> read_words(const Path &file) {
    std::ifstream input(file, std::ios::ate | std::ios::binary);
    const auto size = input.tellg();
    require(size >= 4 && size <= 1048576 && size % 4 == 0);
    std::vector<U> words(size / 4);
    input.seekg(0);
    require(bool(input.read(reinterpret_cast<char *>(words.data()), size)));
    return words;
}

void load_stage(Module &module, const Path &file) {
    auto data = read_words(file);
    require(data.size() >= 5 && data[0] == 0x07230203);
    WGPUShaderSourceSPIRV source = WGPU_SHADER_SOURCE_SPIRV_INIT;
    source.codeSize = data.size();
    source.code = data.data();
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    md.nextInChain = &source.chain;
    module.reset(wgpuDeviceCreateShaderModule(g_device, &md));
}

struct Size {
    U w = 0, h = 0;
    bool operator==(const Size &) const = default;
    std::array<float, 4> vec() const { return {float(w), float(h), 1.f/w, 1.f/h}; }
};

struct Image {
    Size size;
    Handle<WGPUTexture, wgpuTextureRelease> texture;
    View sampled, levels[15];
    U count = 0;

    void init(Size s, WGPUTextureFormat format, bool mip = false) {
        require(s.w && s.h && std::max(s.w, s.h) <= 16384);
        size = s;
        count = mip ? std::bit_width(std::max(s.w, s.h)) : 1;
        WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        td.format = format;
        td.size = {s.w, s.h, 1};
        td.mipLevelCount = count;
        texture.reset(wgpuDeviceCreateTexture(g_device, &td));
        sampled.reset(wgpuTextureCreateView(texture, nullptr));
        for (U i = 0; i < count; ++i) {
            WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
            vd.baseMipLevel = i;
            vd.mipLevelCount = 1;
            levels[i].reset(wgpuTextureCreateView(texture, &vd));
        }
    }
};

void draw(WGPUCommandEncoder enc, WGPUTextureView dst, WGPURenderPipeline pipeline, WGPUBindGroup group) {
    WGPURenderPassColorAttachment color = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    color.view = dst;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDescriptor desc = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    desc.colorAttachmentCount = 1;
    desc.colorAttachments = &color;
    auto rp = wgpuCommandEncoderBeginRenderPass(enc, &desc);
    wgpuRenderPassEncoderSetPipeline(rp, pipeline);
    wgpuRenderPassEncoderSetBindGroup(rp, 0, group, 0, nullptr);
    wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
}

void create_pipeline(Pipeline &pipeline, WGPUBindGroupLayout layout, WGPUShaderModule vs,
                     WGPUShaderModule fs, WGPUTextureFormat format, bool wgsl = false) {
    WGPUPipelineLayoutDescriptor ld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    ld.bindGroupLayoutCount = 1;
    ld.bindGroupLayouts = &layout;
    Handle<WGPUPipelineLayout, wgpuPipelineLayoutRelease> pl;
    if (layout) pl.reset(wgpuDeviceCreatePipelineLayout(g_device, &ld));
    WGPUColorTargetState color = WGPU_COLOR_TARGET_STATE_INIT;
    color.format = format;
    WGPUFragmentState frag = WGPU_FRAGMENT_STATE_INIT;
    frag.module = fs;
    frag.entryPoint = wgsl ? view("fs") : view("main");
    frag.targetCount = 1;
    frag.targets = &color;
    WGPURenderPipelineDescriptor rd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rd.layout = pl;
    rd.vertex.module = vs;
    rd.vertex.entryPoint = wgsl ? view("vs") : view("main");
    rd.fragment = &frag;
    pipeline.reset(wgpuDeviceCreateRenderPipeline(g_device, &rd));
}

struct Uniforms {
    std::array<float, 4> original, source, output, final_size, linearize, scanlines;
    U frame, padding[3];
};

struct Input { int id; bool integer, linear, repeat; };
struct Pass {
    Size size;
    Image targets[2];
    bool feedback = false;
    Input inputs[8];
    U num = 0;
    Pipeline pipeline;
    Handle<WGPUBindGroupLayout, wgpuBindGroupLayoutRelease> layout;
    Handle<WGPUBuffer, wgpuBufferRelease> uniform;
    Group groups[2], mips[2][15];

    void load(std::istream &file, const Path &base, Size src, Size viewport, bool last, int index, int luts) {
        auto dimension = [&](U input, U output) {
            int kind; float scale;
            require(bool(file >> kind >> scale) && kind >= 0 && kind <= 2 && scale > 0);
            const float pixels = (kind == 0 ? input : kind == 1 ? output : 1) * scale;
            require(pixels <= 16384);
            return std::max(1u, U(std::round(pixels)));
        };
        size = {dimension(src.w, viewport.w), dimension(src.h, viewport.h)};
        U fmt; bool mip;
        require(bool(file >> fmt >> mip >> num) && fmt <= 2 && num <= 8);
        const WGPUTextureFormat formats[] = {WGPUTextureFormat_RGBA8Unorm, WGPUTextureFormat_RGBA16Float,
                                             WGPUTextureFormat_RGBA32Uint};
        WGPUBindGroupLayoutEntry entries[17];
        entries[0] = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        entries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        entries[0].buffer.type = WGPUBufferBindingType_Uniform;
        entries[0].buffer.minBindingSize = sizeof(Uniforms);
        for (U i = 0; i < num; ++i) {
            auto &in = inputs[i];
            require(bool(file >> in.id >> in.integer >> in.linear >> in.repeat));
            require(in.id < index && in.id >= -2-luts);
            feedback |= in.id == -2;
            auto &tex = entries[1+2*i], &sampler = entries[2+2*i];
            tex = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            sampler = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            tex.binding = 1+2*i;
            sampler.binding = 2+2*i;
            tex.visibility = sampler.visibility = WGPUShaderStage_Fragment;
            tex.texture.sampleType = in.integer ? WGPUTextureSampleType_Uint : WGPUTextureSampleType_Float;
            tex.texture.viewDimension = WGPUTextureViewDimension_2D;
            sampler.sampler.type = in.linear ? WGPUSamplerBindingType_Filtering : WGPUSamplerBindingType_NonFiltering;
        }
        require(!last || (!feedback && size == viewport));
        if (!last) {
            targets[0].init(size, formats[fmt], mip);
            if (feedback) targets[1].init(size, formats[fmt], mip);
        }
        WGPUBindGroupLayoutDescriptor desc = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        desc.entryCount = 1+2*num;
        desc.entries = entries;
        layout.reset(wgpuDeviceCreateBindGroupLayout(g_device, &desc));
        Module vs, fs;
        load_stage(vs, base.string()+".vert");
        load_stage(fs, base.string()+".frag");
        create_pipeline(pipeline, layout, vs, fs, last ? g_surface_format : formats[fmt]);
        uniform.reset(make_buffer(sizeof(Uniforms), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst));
    }
};

// Guest uses explicit LOD reads from two full mip pyramids.
constexpr const char *downsample = R"(
@group(0) @binding(0) var src: texture_2d<f32>;
@group(0) @binding(1) var smp: sampler;
struct Vertex { @builtin(position) pos: vec4f, @location(0) uv: vec2f }
@vertex fn vs(@builtin(vertex_index) i:u32) -> Vertex {
    let p = vec2f(f32((i<<1u)&2u),f32(i&2u));
    return Vertex(vec4f(p*2.0-1.0,0,1),vec2f(p.x,1.0-p.y));
}
@fragment fn fs(v:Vertex) -> @location(0) vec4f {
    return textureSampleLevel(src,smp,v.uv,0.0);
})";

struct Chain {
    U preset, count, side = 0;
    Size input, viewport;
    U field = 0;
    Image original, lut[4];
    Pass passes[12];
    Pipeline mipmap;
    Handle<WGPUBindGroupLayout, wgpuBindGroupLayoutRelease> mip_layout;
    Handle<WGPUSampler, wgpuSamplerRelease> samplers[4];

    void prepare_mips(Pass &pass, U ping) {
        auto &target = pass.targets[ping];
        if (target.count <= 1) return;
        if (!mipmap.ptr) {
            WGPUShaderSourceWGSL text = WGPU_SHADER_SOURCE_WGSL_INIT;
            text.code = view(downsample);
            WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
            md.nextInChain = &text.chain;
            Module module;
            module.reset(wgpuDeviceCreateShaderModule(g_device, &md));
            create_pipeline(mipmap, nullptr, module, module, WGPUTextureFormat_RGBA8Unorm, true);
            mip_layout.reset(wgpuRenderPipelineGetBindGroupLayout(mipmap, 0));
        }
        for (U i = 1; i < target.count; ++i) {
            WGPUBindGroupEntry e[] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
            e[0].textureView = target.levels[i-1];
            e[1].binding = 1;
            e[1].sampler = samplers[1];
            WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
            bd.layout = mip_layout;
            bd.entries = e;
            bd.entryCount = 2;
            pass.mips[ping][i].reset(wgpuDeviceCreateBindGroup(g_device, &bd));
        }
    }

    void bind(Pass &p, U ping) {
        WGPUBindGroupEntry e[17];
        e[0] = WGPU_BIND_GROUP_ENTRY_INIT;
        e[0].buffer = p.uniform;
        e[0].size = sizeof(Uniforms);
        for (U j = 0; j < p.num; ++j) {
            auto in = p.inputs[j];
            // -1 is OriginalHistory0 (the current original), -2 is the
            // previous result of this pass. Other negatives name LUTs.
            Image &img = in.id == -1 ? original : in.id == -2 ? p.targets[1-ping] :
                         in.id < -2 ? lut[-3-in.id] : passes[in.id].targets[passes[in.id].feedback ? ping : 0];
            auto &tex = e[1+2*j], &smp = e[2+2*j];
            tex = WGPU_BIND_GROUP_ENTRY_INIT;
            smp = WGPU_BIND_GROUP_ENTRY_INIT;
            tex.binding = 1+2*j;
            tex.textureView = img.sampled;
            smp.binding = 2+2*j;
            smp.sampler = samplers[in.linear + 2*in.repeat];
        }
        WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bd.layout = p.layout;
        bd.entries = e;
        bd.entryCount = 1+2*p.num;
        p.groups[ping].reset(wgpuDeviceCreateBindGroup(g_device, &bd));
    }

    void init(U id, Size src, Size output) {
        preset = id;
        input = src;
        viewport = output;
        const Path dir = Path(os::env("DQ5_CRT_DIR")) / names[id];
        std::ifstream file(dir / "chain.txt");
        U luts;
        require(bool(file >> count >> luts) && count == counts[id] && luts <= 4);
        original.init(input, g_surface_format);
        for (U i = 0; i < 4; ++i) {
            WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
            sd.addressModeU = sd.addressModeV = (i & 2) ? WGPUAddressMode_Repeat : WGPUAddressMode_ClampToEdge;
            sd.minFilter = sd.magFilter = (i & 1) ? WGPUFilterMode_Linear : WGPUFilterMode_Nearest;
            sd.mipmapFilter = (i & 1) ? WGPUMipmapFilterMode_Linear : WGPUMipmapFilterMode_Nearest;
            samplers[i].reset(wgpuDeviceCreateSampler(g_device, &sd));
        }
        for (U i = 0; i < luts; ++i) {
            Size s;
            auto data = read_words(dir / ("lut"+std::to_string(i)+".rgba"));
            require(bool(file >> s.w >> s.h) && data.size() == std::uint64_t(s.w)*s.h);
            lut[i].init(s, WGPUTextureFormat_RGBA8Unorm);
            WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
            dst.texture = lut[i].texture;
            WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
            layout.bytesPerRow = s.w*4;
            layout.rowsPerImage = s.h;
            WGPUExtent3D extent{s.w,s.h,1};
            wgpuQueueWriteTexture(g_queue, &dst, data.data(), data.size()*4, &layout, &extent);
        }
        for (U i = 0; i < count; ++i) {
            auto &pass = passes[i];
            pass.load(file, dir/std::to_string(i), i ? passes[i-1].size : input, viewport, i+1 == count, i, luts);
            prepare_mips(pass, 0);
            if (pass.feedback) prepare_mips(pass, 1);
            bind(pass, 0);
            bind(pass, 1);
        }
    }

    Pass &encode(WGPUCommandEncoder enc) {
        // g_field advances only on a new source. A menu repaint or profiling
        // comparison samples the same history, never this field's own output.
        if (field != g_field) {
            field = g_field;
            side ^= 1;
        }
        draw(enc, original.levels[0], g_blit, g_blit_group);
        for (U i = 0; i < count; ++i) {
            auto &p = passes[i];
            const Uniforms u{input.vec(), (i ? passes[i-1].size : input).vec(), p.size.vec(), viewport.vec(),
                             (preset == 4 ? passes[5].size : input).vec(), (preset == 3 ? passes[2].size : input).vec(), field, {}};
            wgpuQueueWriteBuffer(g_queue, p.uniform, 0, &u, sizeof u);
            if (i+1 == count) break;
            U ping = p.feedback ? side : 0;
            auto &target = p.targets[ping];
            draw(enc, target.levels[0], p.pipeline, p.groups[side]);
            for (U j = 1; j < target.count; ++j)
                draw(enc, target.levels[j], mipmap, p.mips[ping][j]);
        }
        return passes[count-1];
    }
};

std::unique_ptr<Chain> active;
U failed = 0;
std::unique_ptr<Chain> load(U id, Size input, Size output) {
    auto candidate = std::make_unique<Chain>();
    wgpuDevicePushErrorScope(g_device, WGPUErrorFilter_Validation);
    bool ok = true;
    try {
        candidate->init(id, input, output);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "[crt] %s: %s\n", names[id], e.what());
        ok = false;
    }
    WGPUPopErrorScopeCallbackInfo cb = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_AllowSpontaneous;
    cb.userdata1 = &ok;
    cb.callback = [](WGPUPopErrorScopeStatus status, WGPUErrorType type, WGPUStringView message, void *data, void *) {
        if (status != WGPUPopErrorScopeStatus_Success || type != WGPUErrorType_NoError) {
            *static_cast<bool *>(data) = false;
            on_error(nullptr, type, message, nullptr, nullptr);
        }
    };
    wgpuDevicePopErrorScope(g_device, cb);
    if (ok) {
        std::fprintf(stderr, "[crt] %s: %u passes, %ux%u -> %ux%u\n", names[id], counts[id], input.w, input.h, output.w, output.h);
    } else {
        candidate.reset();
        std::fprintf(stderr, "[crt] %s unavailable, using Hyllian\n", names[id]);
    }
    return candidate;
}

// Build at most one chain at a time. Never bind intermediate textures or
// feedback from a different viewport. Keep a compatible chain until ready.
struct Pending {
    std::thread thread;
    std::atomic<bool> ready{false};
    std::unique_ptr<Chain> result;
    U requested = 0;
    ~Pending() { if (thread.joinable()) thread.join(); }
    void poll(U id, Size input, Size output) {
        if (thread.joinable()) {
            if (!ready.load(std::memory_order_acquire)) return;
            thread.join();
            if (requested == id && id) {
                if (!result) failed = id;
                else if (!(result->input != input) && !(result->viewport != output)) active = std::move(result);
            }
            result.reset();
        }
        if (!id || id == failed || (active && active->preset == id)) return;
        requested = id;
        ready.store(false, std::memory_order_relaxed);
        try {
            thread = std::thread([this,id,input,output] {
                result = load(id,input,output);
                ready.store(true,std::memory_order_release);
            });
        } catch (const std::system_error &) {
            failed = id;
        }
    }
};
Pending pending;

Pass *prepare(WGPUCommandEncoder enc, U options, Size output) {
    const U id = (options & 0x40000000u) ? (options >> 24) & 7u : 0;
    if (id != failed) failed = 0;
    if (!id || id > 4 || id == failed) {
        pending.poll(0, {}, {});
        active.reset();
        return nullptr;
    }
    Size input = (options & 0x08000000u) ? Size{320,240} : Size{g_last_src.width*g_scale, g_last_src.height*g_scale};
    if (active && (active->input != input || active->viewport != output)) active.reset();
    pending.poll(id,input,output);
    if (failed == id) active.reset();
    return active ? &active->encode(enc) : nullptr;
}
} // namespace crt
