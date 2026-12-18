#!/usr/bin/env python3
"""Build one self-contained Bianca character model from an author's local files."""

import argparse
import json
import math
from pathlib import Path
import re
import struct
import tempfile

from PIL import Image


MAGIC = b"BIAMOD01"
TARGET = "bianca-adult-normal"
BONES = (
    "root", "hips", "spine", "chest", "neck", "head",
    "upperarm_L", "forearm_L", "hand_L", "upperarm_R", "forearm_R", "hand_R",
    "thigh_L", "shin_L", "foot_L", "thigh_R", "shin_R", "foot_R",
    "braid", "braidTip", "skirt",
)
MAX_COUNT = 65535
MAX_TEXELS = 8_388_608
SLUG = re.compile("[a-z0-9-]{1,32}")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def unique_fields(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate field: {key}")
        result[key] = value
    return result


def source_file(base, name, suffix):
    require(isinstance(name, str) and Path(name).suffix.lower() == suffix,
            f"expected a relative {suffix} filename")
    require(not Path(name).is_absolute(), "source paths must be relative")
    path = (base / name).resolve(strict=True)
    require(path.is_relative_to(base) and path.is_file(), f"invalid source path: {name}")
    return path


def vector(values, size, limit, where):
    require(isinstance(values, list) and len(values) == size,
            f"{where}: expected {size} numbers")
    require(all(type(x) in (float, int) and -limit <= x <= limit for x in values),
            f"{where}: components must be finite and in [-{limit}, {limit}]")
    return values


def read_obj(path, weights):
    """Expand UV and normal seams without changing the source position weights."""
    require(isinstance(weights, list), "weights must be an array in OBJ position order")
    positions, uvs, normals = [], [], []
    arrays = {"v": (positions, 3), "vt": (uvs, 2), "vn": (normals, 3)}
    vertices, triangles, corners = [], [], {}
    material = None
    with path.open(encoding="utf-8-sig") as stream:
        for line, text in enumerate(stream, 1):
            tokens = text.partition("#")[0].split()
            if not tokens:
                continue
            op, *args = tokens
            where = f"{path.name}:{line}"
            if op in arrays:
                dest, count = arrays[op]
                require(len(args) == count, f"{where}: expected {count} coordinates")
                dest.append(list(map(float, args)))
            elif op == "usemtl":
                material = " ".join(args)
            elif op == "f":
                require(material, f"{where}: specify usemtl before the first face")
                require(len(args) == 3, f"{where}: triangulate faces before export")
                indices = []
                for token in args:
                    fields = token.split("/")
                    require(len(fields) == 3 and all(s.isdecimal() for s in fields),
                            f"{where}: expected positive position/uv/normal indices")
                    i, j, k = (int(s) - 1 for s in fields)
                    key = (i, j, k)
                    require(0 <= i < min(len(positions), len(weights))
                            and 0 <= j < len(uvs) and 0 <= k < len(normals),
                            f"{where}: invalid index or missing position weight")
                    if key not in corners:
                        corners[key] = len(vertices)
                        u, v = uvs[j]
                        vertices.append([*positions[i], *normals[k], u, 1 - v, weights[i]])
                    indices.append(corners[key])
                require(len(vertices) <= MAX_COUNT and len(triangles) < MAX_COUNT,
                        f"{where}: mesh exceeds the v1 limits")
                triangles.append([*indices, material])
            elif op not in ("o", "g", "s", "mtllib"):
                raise ValueError(f"{where}: unsupported OBJ statement {op}")
    require(len(weights) == len(positions), "expected one weights object per OBJ position")
    return vertices, triangles


def vertex(row, i):
    where = f"vertex {i}"
    require(isinstance(row, list) and len(row) == 9, f"{where}: expected 9 fields")
    vector(row[:3], 3, 2, where + " position")
    normal = vector(row[3:6], 3, 1.1, where + " normal")
    length = math.hypot(*normal)
    require(0.9 <= length <= 1.1, f"{where}: expected a unit normal")
    vector(row[6:8], 2, 16, where + " UV")
    skin = row[8]
    require(isinstance(skin, dict) and 1 <= len(skin) <= 4,
            f"{where}: supply one to four bone weights")
    joints, weights = [0] * 4, [0.0] * 4
    for slot, (name, weight) in enumerate(skin.items()):
        require(name in BONES, f"{where}: unknown bone {name}")
        require(type(weight) in (float, int) and 0 <= weight <= 1,
                f"{where}: invalid weight on {name}")
        joints[slot], weights[slot] = BONES.index(name), weight
    total = math.fsum(weights)
    require(abs(total - 1) <= 0.001, f"{where}: weights must sum to one")
    # Avoid rounding a borderline input outside the runtime's float32 tolerances.
    if abs(total - 1) > 1e-6:
        weights = [w / total for w in weights]
    if abs(length - 1) > 1e-6:
        normal = [x / length for x in normal]
    return struct.pack("<16f", *row[:3], *normal, *row[6:8], *joints, *weights)


def texture(path, remaining):
    with Image.open(path, formats=["PNG"]) as image:
        w, h = image.size
        require(all(1 <= n <= 2048 and (n & (n - 1)) == 0 for n in (w, h)),
                f"{path.name}: each dimension must be a power of two up to 2048")
        require(w * h <= remaining, "combined texture budget exceeded")
        require(not image.is_animated, f"{path.name}: animated PNG is unsupported")
        return w, h, image.convert("RGBA").tobytes()


def encode(recipe, base, variant):
    require(isinstance(recipe, dict), "expected a JSON object")
    require(type(recipe.get("version")) is int and recipe["version"] == 1,
            "expected version 1")
    require(recipe.get("target") == TARGET, f"expected target {TARGET}")
    common = {"version", "target", "pivots", "variants"}
    indexed = common | {"vertices", "triangles"}
    require(set(recipe) in (indexed, common | {"obj", "weights"}),
            "supply pivots, variants and either vertices/triangles or obj/weights")
    pivots = recipe["pivots"]
    require(isinstance(pivots, dict), "pivots must be an object keyed by bone name")
    require(set(pivots) == set(BONES),
            f"missing pivots {sorted(set(BONES) - pivots.keys())}, "
            f"unexpected pivots {sorted(pivots.keys() - set(BONES))}")
    variants = recipe["variants"]
    require(isinstance(variants, dict) and variant in variants, f"unknown variant {variant}")
    textures = variants[variant]
    require(isinstance(textures, dict) and 1 <= len(textures) <= 4,
            "expected one to four named materials")
    for name, slots in variants.items():
        require(SLUG.fullmatch(name), f"invalid variant name: {name}")
        require(isinstance(slots, dict) and slots.keys() == textures.keys(),
                f"{name}: variant materials do not match")
    materials = sorted(textures)
    require(all(name.strip() for name in materials), "empty material name")
    if "obj" in recipe:
        path = source_file(base, recipe["obj"], ".obj")
        vertices, triangles = read_obj(path, recipe["weights"])
    else:
        vertices, triangles = recipe["vertices"], recipe["triangles"]
    require(isinstance(vertices, list) and 3 <= len(vertices) <= MAX_COUNT,
            "expected 3..65535 vertices")
    require(isinstance(triangles, list) and 1 <= len(triangles) <= MAX_COUNT,
            "expected 1..65535 triangles")
    data = bytearray(struct.pack("<8s5I", MAGIC, 1, len(materials), len(vertices),
                                 len(triangles), len(BONES)))
    for name in BONES:
        data.extend(struct.pack("<3f", *vector(pivots[name], 3, 2, name)))
    for i, row in enumerate(vertices):
        data.extend(vertex(row, i))
    for i, row in enumerate(triangles):
        require(isinstance(row, list) and len(row) == 4, f"triangle {i}: expected 4 fields")
        require(all(type(j) is int and 0 <= j < len(vertices) for j in row[:3])
                and len(set(row[:3])) == 3, f"triangle {i}: invalid vertex indices")
        require(row[3] in materials, f"triangle {i}: unknown material {row[3]}")
        data.extend(struct.pack("<4I", *row[:3], materials.index(row[3])))
    remaining = MAX_TEXELS
    for name in materials:
        path = source_file(base, textures[name], ".png")
        w, h, pixels = texture(path, remaining)
        data.extend(struct.pack("<2I", w, h))
        data.extend(pixels)
        remaining -= w * h
    return data


def build(source, variant, output, replace=False):
    require(output.suffix == ".bmodel" and SLUG.fullmatch(output.stem),
            "output must be a 1..32 character lowercase slug with .bmodel extension")
    if output.is_symlink() or (output.exists() and not replace):
        raise ValueError(f"refusing to overwrite {output}")
    source = source.resolve(strict=True)
    recipe = json.loads(source.read_text(encoding="utf-8"), object_pairs_hook=unique_fields)
    data = encode(recipe, source.parent, variant)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        staged = Path(tmp) / output.name
        staged.write_bytes(data)
        staged.replace(output)
    return len(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="author recipe (JSON)")
    parser.add_argument("variant", help="name in the recipe's variants object")
    parser.add_argument("output", type=Path, help="destination SLUG.bmodel")
    parser.add_argument("--replace", action="store_true", help="replace an existing package")
    args = parser.parse_args()
    try:
        size = build(args.source, args.variant, args.output, args.replace)
    except (ValueError, OSError, Image.DecompressionBombError) as exc:
        parser.error(str(exc))
    print(f"{TARGET} / {args.variant} -> {args.output} ({size} bytes)")


if __name__ == "__main__":
    main()
