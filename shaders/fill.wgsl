// Whole CT32/Z24 pages have the same column table. The depth block
// number differs by XOR 24 (64 words per block). Visit every word once
// in storage order and preserve the upper byte of each depth sample.
@compute @workgroup_size(64)
fn solid_surface(@builtin(global_invocation_id) id: vec3<u32>) {
    let p = prm(1u);
    let setup = prm(2u);
    let width = (data[p + 3u] & 65535u) + 1u;
    let height = (data[p + 3u] >> 16u) + 1u;
    let side = id.y >= height;
    let surface = select(0u, 0x100000u, side);
    let y = select(id.y, id.y - height, side);
    // Adjacent lanes write adjacent samples, even at 4x.
    let samples = SCALE * SCALE;
    let word = y * width + id.x / samples;
    let k = id.x % samples;
    let color = (surface + data[setup + 1u] * 64u + word) * SCALE * SCALE;
    let depth = (surface + data[setup + 5u] * 64u + (word ^ 1536u)) * SCALE * SCALE;
    let z = min(data[p + 24u], 0xffffffu);
    let rgba = data[p + 13u];
    let old = atomicLoad(&vram[depth + k]);
    if (data[setup] == 0xea48u) {
        // The dimmer uses the same signed arithmetic shift as plot().
        let a = rgba >> 24u;
        if (z > (old & 0xffffffu) && a < data[setup + 8u]) {
            let dst = atomicLoad(&vram[color + k]);
            let shift = vec3<u32>(0u, 8u, 16u);
            let src = vec3<i32>((vec3<u32>(rgba) >> shift) & vec3<u32>(255u));
            let rgb = vec3<i32>((vec3<u32>(dst) >> shift) & vec3<u32>(255u));
            let value = vec3<u32>(max(rgb + ((-src * i32(a)) >> vec3<u32>(7u)), vec3<i32>(0)));
            atomicStore(&vram[color + k], value.x | (value.y << 8u) | (value.z << 16u) | (a << 24u));
            atomicStore(&vram[depth + k], (old & 0xff000000u) | z);
        }
    } else if ((data[setup] & F_ZMSK) == 0u) {
        atomicStore(&vram[color + k], rgba);
        atomicStore(&vram[depth + k], (old & 0xff000000u) | z);
    } else if ((old & 0xffffffu) <= z) {
        let dst = atomicLoad(&vram[color + k]);
        atomicStore(&vram[color + k], (dst & 0xffffffu) | (rgba & 0xff000000u));
    }
}
