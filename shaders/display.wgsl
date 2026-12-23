/*
   Hyllian's CRT Shader
   with cgwg's magenta/green dotmask
   ported to GLSL/SLANG by DariusG & hunterk
  
   Copyright (C) 2011-2015 Hyllian - sergiogdb@gmail.com

   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to deal
   in the Software without restriction, including without limitation the rights
   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
   copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
   THE SOFTWARE.
*/
// WGSL adaptation of crt-hyllian-fast, libretro/slang-shaders 3f4b8a35.
// The runtime supplies the current and previous display buffers at each present.
const RETRO = @RETRO@;
const FIELDS = @FIELDS@;
const CRT = @CRT@;
const MASK = @MASK@;
const SCAN = @SCAN@;

struct Blit {
    width: u32, height: u32, current: u32, previous: u32,
    blend: u32, out_width: u32, out_height: u32, options: u32,
}
@group(0) @binding(0) var<storage, read> pixels: array<u32>;
@group(0) @binding(1) var<uniform> blit: Blit;

struct Vertex {
    @builtin(position) pos: vec4f,
    @location(0) uv: vec2f,
}

// Compiled presets keep their original defaults outside a live player.
fn retro() -> bool { return select(RETRO, (blit.options & 0x08000000u) != 0u, (blit.options & 0x20000000u) != 0u); }
fn fields() -> bool { return select(FIELDS, (blit.options & 0x10000000u) != 0u, (blit.options & 0x20000000u) != 0u); }
@vertex fn vs(@builtin(vertex_index) i: u32) -> Vertex {
    let p = vec2f(f32((i << 1u) & 2u), f32(i & 2u));
    return Vertex(vec4f(p * 2.0 - 1.0, 0.0, 1.0), vec2f(p.x, 1.0 - p.y));
}

fn pixel(p: vec2i) -> vec3f {
    let pos = vec2u(clamp(p, vec2i(0), vec2i(i32(blit.width)-1, i32(blit.height)-1)));
    let i = pos.y * blit.width + pos.x;
    var rgb = unpack4x8unorm(pixels[blit.current + i]).rgb;
    if (blit.blend != 0u && !fields()) {
        rgb = 0.5 * (rgb + unpack4x8unorm(pixels[blit.previous + i]).rgb);
    }
    return rgb;
}

// Sample the source at the centre of each virtual pixel. The 240-line mode
// filters both axes before decimation. Interlaced fields use alternating rows.
fn tap(x: f32, y: f32, grid: vec2f) -> vec3f {
    let src = vec2f(f32(blit.width), f32(blit.height));
    var center = vec2f(x, y) + 0.5;
    if (fields()) { center.y += select(-0.25, 0.25, (blit.options & 0x80000000u) != 0u); }
    let p = center * src / grid;
    if (!retro()) { return pixel(vec2i(floor(p))); }
    let span = vec2f(0.25, select(0.25, 0.0, fields())) * src / grid;
    let flip = span * vec2f(1.0, -1.0);
    return 0.25 * (pixel(vec2i(floor(p + span))) + pixel(vec2i(floor(p - span)))
                 + pixel(vec2i(floor(p + flip))) + pixel(vec2i(floor(p - flip))));
}

@fragment fn fs(v: Vertex) -> @location(0) vec4f {
    var grid = vec2f(f32(blit.width), f32(blit.height));
    var p = v.uv * grid;
    if (retro()) {
        // A 444-line DQ5 frame has 222 active pairs. Preserve 4:3 inside
        // the 320x240 raster with symmetric blanking on both axes.
        let rows = min(240.0, floor(f32(blit.height) * 0.5));
        grid = vec2f(round(rows * (4.0 / 3.0)), rows);
        p = (v.uv - 0.5) * vec2f(320.0, 240.0) + grid * 0.5;
        if (any(p < vec2f(0.0)) || any(p >= grid)) { return vec4f(0,0,0,1); }
    }
    let x = floor(p.x - 0.5);
    let y = floor(p.y);
    if (!CRT || ((blit.options & 0x20000000u) != 0u && (blit.options & 0x40000000u) == 0u)) { return vec4f(tap(floor(p.x), y, grid), 1.0); }
    let t = fract(p.x - 0.5);
    let a = tap(x - 1.0, y, grid);
    let b = tap(x, y, grid);
    let c = tap(x + 1.0, y, grid);
    let d = tap(x + 2.0, y, grid);
    let rgb = b + 0.5 * t * (c-a + t * (2.0*a-5.0*b+4.0*c-d + t * (3.0*(b-c)+d-a)));
    let beam = clamp(1.5 - SCAN - abs(fract(p.y) - 0.5), 0.0, 1.0);
    let gain = beam * beam * (4.5 - 2.0 * beam);
    let mask = select(vec3f(1.0, 1.0-MASK, 1.0), vec3f(1.0-MASK, 1.0, 1.0-MASK),
                      (u32(v.pos.x) & 1u) != 0u);
    let lum = pow(max(rgb, vec3f(0)), vec3f(2.4)) * gain * mask;
    return vec4f(pow(lum, vec3f(1.0/2.2)), 1.0);
}
