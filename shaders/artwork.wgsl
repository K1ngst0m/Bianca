    let screen = vec2u(gid.xy) / SCALE + vec2u(prm(3u), prm(4u));
    for (var i = 0u; i < prm(19u); i++) {
        let at = 20u + i * 3u;
        let origin = prm(at + 1u);
        let style = prm(at + 2u);
        let pos = screen - vec2u(origin & 65535u, origin >> 16u);
        let extent = vec2u(style & 255u, (style >> 8u) & 255u);
        if (all(pos < extent)) {
            let face = (style & 65536u) != 0u;
            let stride = select(32u, 48u, face);
            let samplePos = pos * SCALE + gid.xy % SCALE;
            var texel: vec2u;
            if (face) {
                // The HUD already compensates for widescreen. Convert the
                // 512x444 canvas to square pixels about the card centre,
                // keeping fractional widths until the final texel lookup.
                let side = f32(extent.y);
                let pixelAspect = (444. * 4.) / (512. * 3.);
                let delta = (vec2f(samplePos) + 0.5) / f32(SCALE) - vec2f(extent) * 0.5;
                let point = delta * vec2f(pixelAspect * side / f32(extent.x), 1.);
                if (extent.y > 48u) {
                    // Draw the rim in the same space as the portrait.
                    let corner = abs(point) - vec2f(side * 0.5 - 4.5);
                    let d = 4.5 - length(max(corner, vec2f(0.))) - min(max(corner.x, corner.y), 0.);
                    let rim = windowRim(d * 2., 1.4 / f32(SCALE));
                    let scene = unpack4x8unorm(c).rgb;
                    let inset = mix(scene, vec3f(0.045, 0.055, 0.075), 0.78 * smoothstep(0., 2., d));
                    c = pack4x8unorm(vec4f(mix(inset, vec3f(rim.x), rim.y), 1.));
                }
                if (any(abs(point) >= vec2f(24.))) { continue; }
                texel = vec2u(point + vec2f(24.));
            } else {
                // Each item starts at its first opaque row and column.
                let source = vec2u((style >> 18u) & 63u, style >> 24u);
                texel = ((samplePos * 2u + 1u) * source) / (extent * SCALE * 2u);
            }
            let pixel = tables[prm(at) + texel.y * stride + texel.x];
            if ((pixel >> 24u) != 0u) {
                c = pixel;
                if ((style & 131072u) != 0u) {
                    let gray = dot(unpack4x8unorm(pixel).rgb, vec3f(.21, .72, .07));
                    c = pack4x8unorm(vec4f(vec3f(gray * .65), 1.0));
                }
            }
        }
    }
