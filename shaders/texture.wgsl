// Replacement textures (textures.hpp): bit 31 of the decoded address marks one,
// bits 28 to 30 hold log2 of its scale. Every halving down to the original size
// follows the full image. The console reads the nearest texel. That aliases at
// four times the detail, so replacements are always filtered.
var<private> texel_dx: vec2<f32> = vec2<f32>(0.0);  // original texels between two samples of the picture
var<private> texel_dy: vec2<f32> = vec2<f32>(0.0);
var<private> texel_lo: vec2<f32> = vec2<f32>(-1e9);  // the texels a flat piece covers
var<private> texel_hi: vec2<f32> = vec2<f32>(1e9);

fn replaced(s: Setup) -> bool {
    return s.dec != 0xFFFFFFFFu && (s.dec >> 31u) != 0u;
}

// Texture coordinates (S, T, Q) at a sample and their change to the next native pixel.
fn measure_texels(s: Setup, at: vec3<f32>, dx: vec3<f32>, dy: vec3<f32>) {
    var scale = vec2<f32>(1.0 / 16.0);
    var gx = dx.xy;
    var gy = dy.xy;
    if (!has(s, F_FST)) {
        let q = select(at.z, 1.0, at.z == 0.0);
        gx -= at.xy / q * dx.z;
        gy -= at.xy / q * dy.z;
        scale = vec2<f32>(f32(1u << s.tw), f32(1u << s.th)) / q;
    }
    texel_dx = gx * scale / f32(SCALE);
    texel_dy = gy * scale / f32(SCALE);
}

fn texel_at(s: Setup, t: vec3<f32>) -> vec2<f32> {
    if (has(s, F_FST)) {
        return t.xy / 16.0;
    }
    return t.xy / select(t.z, 1.0, t.z == 0.0) * vec2<f32>(f32(1u << s.tw), f32(1u << s.th));
}

// The place in a sprite (origin and size in `box`) that a sample reads. Native 2D art puts
// a texel's center or its first edge on the pixel's corner. Either way the pixel shows all
// of that texel, and nothing past the ones the sprite covers.
fn replacement_sprite(s: Setup, a: vec3<f32>, b: vec3<f32>, change: vec2<f32>, box: vec4<f32>, at: vec2<f32>, pixel: vec2<f32>) -> vec2<f32> {
    let step = change / select(box.zw, vec2<f32>(1.0), box.zw == vec2<f32>(0.0));
    texel_dx = vec2<f32>(step.x / f32(SCALE), 0.0);
    texel_dy = vec2<f32>(0.0, step.y / f32(SCALE));
    let start = texel_at(s, vec3<f32>(a.xy, b.z));
    let finish = texel_at(s, b);
    let first = select(ceil(start), floor(start), change >= vec2<f32>(0.0));
    let last = select(ceil(finish), floor(finish), change >= vec2<f32>(0.0));
    texel_lo = min(first, last);
    texel_hi = max(first, last);
    let half = vec2<f32>(0.5 / f32(SCALE));
    if (has(s, F_BILINEAR)) {
        return at + half - vec2<f32>(0.5);
    }
    let same = abs(abs(step) - vec2<f32>(1.0)) <= vec2<f32>(0.02);
    let shown = start + (pixel - box.xy) * step;
    let shift = (vec2<f32>(0.5) - (shown - floor(shown))) * sign(step) - vec2<f32>(0.5);
    return at + half + select(vec2<f32>(0.0), shift, same);
}

fn replacement_axis(v: i32, size: u32, m: u32, mn: u32, mx: u32, shift: u32) -> u32 {
    if (m == 3u) {  // region repeat works on whole texels
        let part = u32(v) & ((1u << shift) - 1u);
        return (u32(wrap_coord(v >> shift, i32(1u << size), m, mn, mx)) << shift) | part;
    }
    return u32(wrap_coord(v, i32(1u << (size + shift)), m, mn << shift, ((mx + 1u) << shift) - 1u));
}

fn replacement_texel(at: u32) -> vec4<f32> {
    let c = decoded[min(at, arrayLength(&decoded) - 1u)];
    return vec4<f32>(vec4<u32>(c & 0xFFu, (c >> 8u) & 0xFFu, (c >> 16u) & 0xFFu, c >> 24u));
}

// The hidden color of clear texels is often black. Weigh colors by their alpha, or a cut-out
// shape gets a dark outline.
fn replacement_mix(a: vec4<f32>, b: vec4<f32>, t: f32) -> vec4<f32> {
    let alpha = mix(a.w, b.w, t);
    if (alpha <= 0.0) {
        return vec4<f32>(mix(a.xyz, b.xyz, t), 0.0);
    }
    return vec4<f32>(mix(a.xyz, b.xyz, t * b.w / alpha), alpha);
}

fn replacement_level(s: Setup, uv: vec2<f32>, level: u32) -> vec4<f32> {
    let full = (s.dec >> 28u) & 7u;
    let shift = full - level;
    let size = 4u << (s.tw + s.th + 2u * full);
    let base = (s.dec & 0x0FFFFFFFu) + (size - (size >> (2u * level))) / 3u;
    let p = uv * f32(1u << shift) - vec2<f32>(0.5);
    let corner = vec2<i32>(floor(p));
    let part = p - floor(p);
    let mu = mode(s, 24u, 2u);
    let mv = mode(s, 26u, 2u);
    let xa = replacement_axis(corner.x, s.tw, mu, s.minu, s.maxu, shift);
    let xb = replacement_axis(corner.x + 1, s.tw, mu, s.minu, s.maxu, shift);
    let ya = base + (replacement_axis(corner.y, s.th, mv, s.minv, s.maxv, shift) << (s.tw + shift));
    let yb = base + (replacement_axis(corner.y + 1, s.th, mv, s.minv, s.maxv, shift) << (s.tw + shift));
    let top = replacement_mix(replacement_texel(ya + xa), replacement_texel(ya + xb), part.x);
    let bottom = replacement_mix(replacement_texel(yb + xa), replacement_texel(yb + xb), part.x);
    return replacement_mix(top, bottom, part.y);
}

fn sample_replacement(s: Setup, u: f32, v: f32) -> u32 {
    let full = (s.dec >> 28u) & 7u;
    // Between the two axes of the footprint, so slanted ground stays clear.
    let area = max(dot(texel_dx, texel_dx), 1e-12) * max(dot(texel_dy, texel_dy), 1e-12);
    let lod = clamp(0.25 * log2(area) + f32(full), 0.0, f32(full));
    let level = u32(lod);
    let blend = lod - f32(level);
    let edge = vec2<f32>(0.5 / f32(1u << (full - level)));
    let uv = clamp(vec2<f32>(u, v), min(texel_lo + edge, (texel_lo + texel_hi) * 0.5), max(texel_hi - edge, (texel_lo + texel_hi) * 0.5));
    var color = replacement_level(s, uv, level);
    if (blend >= 0.02 && level < full) {
        color = replacement_mix(color, replacement_level(s, uv, level + 1u), blend);
    }
    let o = vec4<u32>(clamp(color + vec4<f32>(0.5), vec4<f32>(0.0), vec4<f32>(255.0)));
    return o.x | (o.y << 8u) | (o.z << 16u) | (o.w << 24u);
}
