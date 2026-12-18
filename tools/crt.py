"""Compile Bianca's pinned Slang presets for the WebGPU player at build time."""
import argparse
import gzip
import hashlib
import io
import json
import shutil
import tarfile
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from PIL import Image

BEANS = "shaders/crt-beans/presets/crt-beans"
PRESETS = {
    "zfast-crt": "zfast-crt.slangp",
    "crt-beans-fast-rgb": BEANS + "-fast-rgb.slangp",
    "crt-beans-rgb": BEANS + "-rgb.slangp",
    "crt-guest-advanced": "crt-guest-advanced.slangp",
}
SIZES = ["OriginalSize", "SourceSize", "OutputSize", "FinalViewportSize",
         "LinearizePassSize", "ScanlinesSize"]
HEADER = """
layout(std140, set=0, binding=0) uniform Bianca {
    vec4 original, sourceSize, outputSize, finalSize, linearSize, scanSize;
    uint frame;
} bi;
"""
DYNAMIC = dict(zip(SIZES, ["bi.original", "bi.sourceSize", "bi.outputSize", "bi.finalSize",
                           "bi.linearSize", "bi.scanSize"]))
DYNAMIC.update(FrameCount="bi.frame", Rotation="0u", MVP="mat4(1.0)")


def expand(path):
    return re.sub(r'^\s*#include\s+"([^"]+)"', lambda m: expand(path.parent / m[1]) + "\n",
                  path.read_text(), flags=re.M)


def compile_stage(folder, path, shader, stage, params, bindings, border):
    """Adapt Slang's Vulkan interfaces, keeping the upstream vertex and fragment calculations."""
    # Resolve the Slang defines before specializing parameters. This also handles
    # names defined in terms of identically named fields in the parameter block.
    shader = re.sub(r'^\s*#pragma.*$', '', shader, flags=re.M)
    cmd = ["glslangValidator", "--stdin", "-S", stage]
    pre = subprocess.check_output(cmd + ["-E"], input=shader, text=True)
    pre = re.sub(r'layout\s*\([^)]*\)\s*uniform\s+(UBO|Push)\s*\{[^}]*\}\s*\w*\s*;', '', pre)
    pre = re.sub(r'\b(?:global|params)\s*\.\s*(\w+)', lambda m: params[m[1]], pre)
    pre = re.sub(r'\bMVP\b', 'mat4(1.0)', pre)
    pre = re.sub(r'^\s*#version.*$', '', pre, flags=re.M)
    # Texture coordinates start at the top left. WebGPU clip Y points up.
    if stage == "vert":
        pre = re.sub(r'layout\s*\([^)]*\)\s*in\s+vec[24]\s+(Position|TexCoord)\s*;', '', pre)
        pre = re.sub(r'void\s+main\s*\(\s*\)\s*\{', """void main() {
            vec2 TexCoord = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
            vec4 Position = vec4(TexCoord * vec2(2,-2) + vec2(-1,1), 0.0, 1.0);
        """, pre)
    # WebGPU uses distinct texture and sampler bindings. In the Beans RGB
    # bandwidth filter the function argument is always the global Source.
    pre = re.sub(r',\s*sampler2D\s+Source\s*\)', ')', pre)
    pre = re.sub(r'(low_pass\s*\([^;]+?),\s*Source\s*\)', r'\1)', pre)

    if border and stage == 'frag':
        # WebGPU has no transparent border sampler. Weight the clamped
        # bilinear footprint by its overlap with the texture. Only the
        # linear Source reads use this, never texelFetch or the noise LUT.
        pre = re.sub(r'\btexture(Lod)?\s*\(\s*Source\s*,', 'sampleBorder(', pre)

    def split(m):
        prefix, name = m.groups()
        offset = 1 + len(bindings) * 2
        bindings.append((name, prefix == 'u'))
        declarations = f"""
layout(binding={offset}) uniform {prefix}texture2D tex_{name};
layout(binding={offset+1}) uniform sampler smp_{name};
#define {name} {prefix}sampler2D(tex_{name},smp_{name})
"""
        if border and name == 'Source':
            declarations += """
vec4 sampleBorder(vec2 uv, float lod) {
    vec2 extent = vec2(textureSize(Source, 0));
    vec2 w = clamp(min(uv, vec2(1.0) - uv) * extent + 0.5, 0.0, 1.0);
    return textureLod(Source, uv, lod) * (w.x * w.y);
}
vec4 sampleBorder(vec2 uv) { return sampleBorder(uv, 0.0); }
"""
        return declarations

    pre = re.sub(r'layout\s*\([^)]*\)\s*uniform\s+(u?)sampler2D\s+(\w+)\s*;', split, pre)
    text = "#version 450\n" + HEADER + pre
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "stage.spv"
        subprocess.run(cmd + ["--quiet", "-V", "-Os", "-o", out], input=text, text=True, check=True)
        binary = out.read_bytes()
        # Guest defaults to TNTC=0. Verify the optimizer actually removed
        # all optional color LUTs before omitting those unused descriptors.
        if stage == "frag" and any(name.startswith("SamplerLUT") for name, _ in bindings):
            if params["TNTC"] != "0.0" or [n for n, _ in bindings[2:]] != [f"SamplerLUT{i}" for i in range(1,5)]:
                raise ValueError("unexpected Guest LUT configuration")
            words = struct.unpack(f"<{len(binary)//4}I", binary)
            i = 5
            while i < len(words):
                # OpDecorate ... Binding
                if words[i] & 65535 == 71 and words[i+2] == 33 and words[i+3] >= 5:
                    raise ValueError("Guest LUT binding survived specialization")
                i += words[i] >> 16
            del bindings[2:]
        (folder / (path + "." + stage)).write_bytes(binary)


def compile_preset(preset, folder):
    folder.mkdir(parents=True, exist_ok=True)
    cfg = {key: val.strip().strip('"') for key, val in
           re.findall(r'^(\w+)\s*=\s*(.+)$', preset.read_text(), re.M)}
    count = int(cfg['shaders'])
    ids = {cfg[f'alias{i}']: i for i in range(count) if f'alias{i}' in cfg}
    ids.update(OriginalHistory0=-1, AfterglowPassFeedback=-2, AvgLumPassFeedback=-2)
    luts = cfg.get("textures", "").split(";") if 'textures' in cfg else []
    if preset.name == "crt-guest-advanced.slangp":
        luts = []
    lines = [f"{count} {len(luts)}"]
    for j, name in enumerate(luts):
        image = Image.open(preset.parent / cfg[name]).convert('RGBA')
        (folder / f'lut{j}.rgba').write_bytes(image.tobytes())
        lines.append(f"{image.width} {image.height}")
        ids[name] = -3 - j
    for i in range(count):
        src = preset.parent / cfg[f'shader{i}']
        shader = expand(src)
        common, vs, fs = re.split(r'#pragma\s+stage\s+(?:vertex|fragment)', shader)
        params = {k: str(float(cfg.get(k, v))) for k, v in
                  re.findall(r'^\s*#pragma\s+parameter\s+(\w+)\s+"[^"]*"\s+([-+.0-9eE]+)', shader, re.M)}
        params.update(DYNAMIC)
        bindings = []
        print(folder.name, i, src.name, flush=True)
        border = cfg.get(f"wrap_mode{i}") == "clamp_to_border" and cfg.get(f"filter_linear{i}") == "true"
        for stage, body in [('vert', vs), ('frag', fs)]:
            compile_stage(folder, str(i), common + body, stage, params, bindings, border)
        fmt = re.search(r'^\s*#pragma\s+format\s+(\w+)', shader, re.M)
        pixel = {"R16G16B16A16_SFLOAT": 1, "R32G32B32A32_UINT": 2}[fmt[1]] if fmt else int(
            cfg.get(f'float_framebuffer{i}') == 'true')
        dims = []
        for axis in "xy":
            def value(key, default):
                return cfg.get(f'{key}_{axis}{i}', cfg.get(f'{key}{i}', default))
            kind = value("scale_type", "viewport" if i == count-1 else "source")
            dims.extend([["source", "viewport", "absolute"].index(kind), float(value("scale", 1))])
        mip = int(cfg.get(f'mipmap_input{i+1}') == 'true')
        lines.append(" ".join(map(str, [*dims, pixel, mip, len(bindings)])))
        for name, uint in bindings:
            idx = i-1 if name == 'Source' else ids[name]
            if idx <= -3:
                linear = cfg.get(name + "_linear") == "true"
                repeat = cfg.get(name + "_wrap_mode") == "repeat"
            else:
                linear = cfg.get(f"filter_linear{i}") == "true"
                repeat = False
            lines.append(f"{idx} {int(uint)} {int(linear)} {int(repeat)}")
    (folder / 'chain.txt').write_text("\n".join(lines) + "\n")


def notices(upstream, dest):
    """Bundle the exact shader sources and converter, with no unlisted files."""
    src = Path(__file__).resolve().parents[1]
    docs = src / 'shaders/upstream'
    dest.mkdir(parents=True, exist_ok=True)
    lock = json.loads((docs / "sources.lock.json").read_text())
    files = {"tools/crt.py": Path(__file__), "shaders/chain.hpp": src / "shaders/chain.hpp"}
    for name in ("README.md", "sources.lock.json", "CRT-Beans-LICENSE.txt", "GPL-2.0.txt", "CC0-1.0.txt"):
        shutil.copyfile(docs / name, dest / name)
    for name, digest in lock["sha256"].items():
        if "/advanced/lut/" in name:
            continue
        path = upstream / name
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError("shader source mismatch: " + name)
        files["slang/" + name] = path
    result = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=result, mtime=0) as stream:
        with tarfile.open(fileobj=stream, mode="w") as archive:
            for name, path in sorted(files.items()):
                data = path.read_bytes()
                info = tarfile.TarInfo(name)
                info.size = len(data)
                archive.addfile(info, io.BytesIO(data))
    (dest / "source.tar.gz").write_bytes(result.getvalue())
    (dest / "BUILD.txt").write_text(
        "Bianca WebGPU adaptation, 2026-12-17. See README.md and the notices in each source.\n"
        "zfast and Guest adaptations and the shader converter are GPL-2.0-or-later.\n"
        "CRT-Beans is MIT. The converter separates sampler bindings, adapts vertex coordinates\n"
        "and specializes defaults, including Guest TNTC=0. No optional color LUTs are bundled.\n"
        "Extract source.tar.gz into an empty directory. Install Python 3.11+, Pillow and\n"
        "glslangValidator with SPIR-V optimization. Run python3 tools/crt.py slang crt\n"
        "to recreate the crt/ directory next to the player.\n")


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("upstream", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--notices", type=Path, help="write licenses and corresponding shader sources")
    args = p.parse_args()
    for slug, relative in PRESETS.items():
        compile_preset(args.upstream / 'crt' / relative, args.output / slug)
    if args.notices:
        notices(args.upstream, args.notices)
