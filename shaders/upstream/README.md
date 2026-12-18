# Pinned CRT shader sources

The build inputs come from [libretro/slang-shaders at 3f4b8a35](https://github.com/libretro/slang-shaders/tree/3f4b8a3570d77de3f954effe053f62e855350885/crt). The lock records the preset paths, passes in execution order, file sets and SHA-256 hashes. The 39 unique files include five PNG textures and the CRT-Beans license. Keep upstream line endings intact.

From the repository root, use an empty or matching build directory. The helper prints the selected preset paths in order. It reuses matching files and stops on any digest mismatch.

```sh
python3 shaders/upstream/fetch.py build/slang
python3 shaders/upstream/fetch.py build/slang --check
```

For an offline build, add `--source /path/to/slang-shaders` to the first command. Each `--preset NAME` adds one preset to a selection. Omitting this option selects all four. The helper only fetches inputs and verifies bytes. No game files are involved.

| Name | Passes | Key dependencies |
| --- | ---: | --- |
| [zfast-crt](https://github.com/libretro/slang-shaders/blob/3f4b8a3570d77de3f954effe053f62e855350885/crt/zfast-crt.slangp) | 1 | Fine mask wrapper, shared implementation, linear sampling |
| [crt-beans-fast-rgb](https://github.com/libretro/slang-shaders/blob/3f4b8a3570d77de3f954effe053f62e855350885/crt/shaders/crt-beans/presets/crt-beans-fast-rgb.slangp) | 3 | Analog RGB, horizontal scanlines, vertical output |
| [crt-beans-rgb](https://github.com/libretro/slang-shaders/blob/3f4b8a3570d77de3f954effe053f62e855350885/crt/shaders/crt-beans/presets/crt-beans-rgb.slangp) | 11 | Analog RGB, horizontal and vertical scanlines, three downsample passes, two blur passes, two upsample passes, composite with blue noise |
| [crt-guest-advanced](https://github.com/libretro/slang-shaders/blob/3f4b8a3570d77de3f954effe053f62e855350885/crt/crt-guest-advanced.slangp) | 12 | Two stock passes, afterglow, prepass, average luminance, linearization, Gaussian pair, bloom pair, CRT and deconvergence |

Both [RGB presets](https://github.com/libretro/slang-shaders/pull/988) start with `analog/rgb.slang` at 1800 pixels wide and the original height. Their next pass outputs unsigned RGBA32, consumed by a `usampler2D`. The full preset samples the 64 by 64 noise texture with repeat wrapping. Its dither varies with frame count.

Guest uses separate feedback for afterglow and average luminance. [OriginalHistory0](https://github.com/libretro/slang-shaders/blob/3f4b8a3570d77de3f954effe053f62e855350885/README.md#L500-L508) means the current input. Preserve the mipmap requests on passes 3 and 4 and floating-point targets on passes 5 through 10.

## Packaging and attribution

- CRT-Beans carries the [MIT license](CRT-Beans-LICENSE.txt), copyright 2024 Andrew Duffey. Keep the notice and license with copies and substantial portions, including translated shaders. The RGB preset credits [Christoph Peters' noise textures](https://github.com/Calinou/free-blue-noise-textures) under [CC0 1.0](CC0-1.0.txt).
- [zfast](https://github.com/libretro/slang-shaders/blob/3f4b8a3570d77de3f954effe053f62e855350885/crt/shaders/zfast_crt/zfast_crt_impl.inc) credits Greg Hogan (SoltanGris42), 2017. [Guest](https://github.com/libretro/slang-shaders/tree/3f4b8a3570d77de3f954effe053f62e855350885/crt/shaders/guest/advanced) credits guest(r) and Dr. Venom. The zfast implementation and the ten non-stock Guest passes specify GPL-2.0-or-later. Retain the full notices in each source, including embedded attribution, and supply the [GPL text](GPL-2.0.txt). The preset descriptors, zfast wrapper and Guest stock pass lack separate license headers. Keep their provenance with the shader families.
- For distribution under GPL version 2, see sections 1–3. Mark changes and dates prominently, license covered modifications accordingly and provide the complete corresponding source for distributed object code, including the conversion and build scripts. Shipping the source alongside the generated shaders is one route. A hash list or an upstream link alone does not provide that source. Check the scope of the combined distribution before shipping embedded code.
- The four Guest color LUTs have no individual license notice in this revision. The [upstream notes](https://github.com/libretro/slang-shaders/blob/3f4b8a3570d77de3f954effe053f62e855350885/crt/shaders/guest/advanced/README_old) describe multiple origins. Keep those files out of public artifacts unless their redistribution terms are established. The default [TNTC value of zero](https://github.com/libretro/slang-shaders/blob/3f4b8a3570d77de3f954effe053f62e855350885/crt/shaders/guest/advanced/pre-shaders-afterglow.slang#L277-L322) bypasses all four lookups. A default-only build can specialize that branch, omit the unused texture bindings and disable nonzero TNTC settings. The lock retains the complete upstream recipe for independent comparisons.
