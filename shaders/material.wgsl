    // The host marks only validated replacement triangles. Material slots
    // are one-based. The last 18 table words describe six RGBA8 pages.
    if (material != 0u && material <= 4u && at.q > 0.0) {
        let entry = arrayLength(&tables) - 18u + 3u * (material - 1u);
        let base = tables[entry];
        let dims = vec2<u32>(tables[entry+1u], tables[entry+2u]);
        let uv = fract(vec2<f32>(at.s, at.t) / at.q) * vec2<f32>(dims) - 0.5;
        let mask = dims - vec2<u32>(1u);
        let lo = vec2<u32>(vec2<i32>(floor(uv))) & mask;
        let hi = (lo + vec2<u32>(1u)) & mask;
        let f = fract(uv);
        let c00 = unpack4x8unorm(tables[base + lo.x + dims.x * lo.y]);
        let c10 = unpack4x8unorm(tables[base + hi.x + dims.x * lo.y]);
        let c01 = unpack4x8unorm(tables[base + lo.x + dims.x * hi.y]);
        let c11 = unpack4x8unorm(tables[base + hi.x + dims.x * hi.y]);
        let tx = mix(mix(c00, c10, f.x), mix(c01, c11, f.x), f.y);
        if (tx.a < 0.45) { return; }
        var normal = normalize(vec3<f32>(at.r, at.g, at.b) - vec3<f32>(127.5));
        if (normal.z < 0.0) { normal = -normal; }
        let sun = normalize(vec3<f32>(-0.56, 0.84, 1.0));
        let light = 0.71 + 0.44 * max(0.0, dot(normal, sun));
        let spec = 0.045 * pow(max(0.0, reflect(-sun, normal).z), 24.0);
        let rgb = (tx.rgb * light + vec3<f32>(spec)) * (0.44 + at.f / 325.0);
        r = clamp255(i32(rgb.r * 255.0));
        g = clamp255(i32(rgb.g * 255.0));
        b = clamp255(i32(rgb.b * 255.0));
        a = 128;
    }

    // Painted resident rigs carry linear vertex tint, independent of the
    // normal-lit outfit shader. Apply tint once, then return to sRGB.
    // The statue reuses the adult texture and retains its painted shading.
    if (material >= 5u && material <= 7u && at.q > 0.0) {
        let entry = arrayLength(&tables) - 18u + 3u * (min(material, 6u) - 1u);
        let dims = vec2<u32>(tables[entry+1u], tables[entry+2u]);
        let uv = clamp(vec2<f32>(at.s, at.t) / at.q, vec2<f32>(0.0), vec2<f32>(1.0));
        let p = min(vec2<u32>(uv * vec2<f32>(dims)), dims - vec2<u32>(1u));
        let texel = unpack4x8unorm(tables[tables[entry] + p.x + dims.x*p.y]);
        if (texel.a < 0.45) { return; }
        let c = texel.rgb;
        let linear = select(pow((c + 0.055) / 1.055, vec3<f32>(2.4)), c / 12.92, c <= vec3<f32>(0.04045));
        let shaded = linear * vec3<f32>(at.r, at.g, at.b) / 255.0;
        var paint = select(1.055 * pow(shaded, vec3<f32>(1.0 / 2.4)) - 0.055, 12.92 * shaded,
                           shaded <= vec3<f32>(0.0031308));
        if (material == 7u) {
            let tone = dot(paint, vec3<f32>(0.30, 0.58, 0.12));
            let rock = mix(vec3<f32>(0.20, 0.18, 0.20), vec3<f32>(0.50, 0.60, 0.62), tone);
            paint = rock * (0.63 + at.f * (0.56 / 255.0));
        }
        r = clamp255(i32(255.0 * paint.r + 0.5));
        g = clamp255(i32(255.0 * paint.g + 0.5));
        b = clamp255(i32(255.0 * paint.b + 0.5));
        a = 128;
    }
