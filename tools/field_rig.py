"""Convert a pair of self-contained, painted glTF field rigs. No external references."""
import argparse
import io
import json
import math
from pathlib import Path
import struct
import tempfile

from PIL import Image

from model_pack import BONES, MAX_COUNT, require, unique_fields


class Rig:
    def __init__(self, path):
        require(path.stat().st_size <= 32 << 20, "GLB exceeds 32 MiB")
        blob = path.read_bytes()
        magic, version, size, length, tag = struct.unpack_from("<4sIII4s", blob)
        require(magic == b"glTF" and version == 2 and size == len(blob) and tag == b"JSON",
                "expected a binary glTF 2.0 file")
        end = 20 + length
        self.doc = json.loads(blob[20:end].decode("utf-8"), object_pairs_hook=unique_fields)
        length, tag = struct.unpack_from("<I4s", blob, end)
        self.data = memoryview(blob)[end + 8:]
        buf, = self.doc["buffers"]
        require(tag == b"BIN\0" and len(self.data) == length and "uri" not in buf and
                0 <= length - buf["byteLength"] < 4, "embed all data in a single binary chunk")

    def buffer(self, index):
        require(type(index) is int and index >= 0, "invalid buffer view index")
        view = self.doc["bufferViews"][index]
        start, size = view.get("byteOffset", 0), view["byteLength"]
        require(view["buffer"] == 0 and 0 <= start < start + size <= len(self.data), "invalid buffer view")
        return self.data[start:start + size], view.get("byteStride")

    def read(self, index, shape, formats=(5126,), limit=MAX_COUNT):
        require(type(index) is int and index >= 0, "invalid accessor index")
        row = self.doc["accessors"][index]
        kind, count = row["componentType"], row["count"]
        require(row["type"] == shape and kind in formats and "sparse" not in row and 0 < count <= limit,
                "unexpected mesh attribute type or count")
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[shape]
        unpack = struct.Struct("<" + str(width) + {5121: "B", 5123: "H", 5125: "I", 5126: "f"}[kind])
        data, step = self.buffer(row["bufferView"])
        start = row.get("byteOffset", 0)
        step = step or unpack.size
        require(step >= unpack.size and start >= 0 and start + step*(count-1) + unpack.size <= len(data),
                "accessor exceeds its buffer")
        values = [unpack.unpack_from(data, start + j * step) for j in range(count)]
        if row.get("normalized"):
            require(kind in (5121, 5123), "invalid normalized component")
            maximum = 255 if kind == 5121 else 65535
            return [tuple(x/maximum for x in v) for v in values]
        return values

    @staticmethod
    def pivot(m, height):
        # Inverse binds are column-major affine maps from mesh space to joint space.
        # Solve M * pivot = (0,0,0,1), including nonidentity joint rest rotations.
        require(all(math.isfinite(x) for x in m) and
                all(abs(m[j] - int(j == 15)) < 1e-5 for j in (3, 7, 11, 15)), "invalid bind")
        a = [[m[4*j+i] for j in range(4)] for i in range(3)]
        for col in range(3):
            k = max(range(col, 3), key=lambda i: abs(a[i][col]))
            a[col], a[k] = a[k], a[col]
            require(abs(a[col][col]) > 1e-7, "singular bind matrix")
            a[col] = [x/a[col][col] for x in a[col]]
            for i in range(3):
                if i != col:
                    a[i] = [x - a[i][col]*y for x, y in zip(a[i], a[col])]
        p = tuple(-v[3]/height for v in a)
        require(all(abs(x) <= 2 for x in p), "pivot outside field rig")
        return p

    def pack(self, target):
        doc = self.doc
        mesh, = doc["meshes"]
        skin, = doc["skins"]
        primitive, = mesh["primitives"]
        require(primitive.get("mode", 4) == 4 and "targets" not in primitive and
                len(skin["joints"]) == len(BONES), "expected triangles on the field skeleton")
        node, = [v for v in doc["nodes"] if "mesh" in v]
        require(node["mesh"] == node["skin"] == 0, "mesh must use the embedded skin")
        order = [doc["nodes"][i]["name"] for i in skin["joints"]]
        require(set(order) == set(BONES), "joint names do not match the field skeleton")
        remap = [BONES.index(k) for k in order]
        binds = self.read(skin["inverseBindMatrices"], "MAT4")
        require(len(binds) == len(BONES), "missing inverse binds")
        attrs = primitive["attributes"]
        points = self.read(attrs["POSITION"], "VEC3")
        height = max(p[1] for p in points)
        require(0.01 < height < 1000 and abs(min(p[1] for p in points)) < height * .01, "place soles at Y=0")
        normals = self.read(attrs["NORMAL"], "VEC3")
        uv = self.read(attrs["TEXCOORD_0"], "VEC2")
        colors = self.read(attrs["COLOR_0"], "VEC4", (5121, 5123, 5126))
        joints = self.read(attrs["JOINTS_0"], "VEC4", (5121, 5123))
        weights = self.read(attrs["WEIGHTS_0"], "VEC4", (5121, 5123, 5126))
        indices = self.read(primitive["indices"], "SCALAR", (5121, 5123, 5125), MAX_COUNT*3)
        require(len(indices) % 3 == 0, "incomplete triangle")
        material = doc["materials"][primitive["material"]]
        require("KHR_materials_unlit" in material.get("extensions", {}), "expected unlit paint")
        base = material["pbrMetallicRoughness"]["baseColorTexture"]
        tex = doc["textures"][base["index"]]
        pic = doc["images"][tex["source"]]
        require(pic["mimeType"] == "image/png" and "uri" not in pic and base.get("texCoord", 0) == 0,
                "embed a PNG atlas on the first UV set")
        with Image.open(io.BytesIO(self.buffer(pic["bufferView"])[0]), formats=["PNG"]) as image:
            require(all(1 <= s <= 1024 and not s & (s - 1) for s in image.size), "expected power-of-two atlas")
            pixels = image.convert("RGBA")
        out = bytearray(struct.pack("<8s5I", b"BIAMOD02", target, 1, len(points), len(indices)//3, len(BONES)))
        for name in BONES:
            out.extend(struct.pack("<3f", *self.pivot(binds[order.index(name)], height)))
        lit = bytearray()
        for p, n, t, c, j, w in zip(points, normals, uv, colors, joints, weights, strict=True):
            p = tuple(x/height for x in p)
            require(all(abs(x) <= 2 for x in p) and .8 < sum(x*x for x in n) < 1.21 and
                    all(0 <= x <= 1 for x in t + c + w) and abs(sum(w)-1) < .001 and
                    all(i < len(BONES) for i in j) and c[3] == 1, "invalid field vertex")
            out.extend(struct.pack("<16f", *p, *n, *t, *(remap[i] for i in j), *w))
            lit.extend(round(255*x) for x in c)
        out.extend(lit)
        for i in range(0, len(indices), 3):
            face = [a[0] for a in indices[i:i+3]]
            require(len(set(face)) == 3 and max(face) < len(points), "invalid triangle")
            out.extend(struct.pack("<4I", *face, 0))
        out.extend(struct.pack("<2I", *pixels.size))
        out.extend(pixels.tobytes())
        return out


def install(folder, dest):
    dest.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=dest) as tmp:
        files = []
        for age, target in (("Young", 2), ("Adult", 3)):
            data = Rig(folder/f"Debora-{age}.glb").pack(target)
            file = Path(tmp)/f"debora-{age.lower()}.bmodel"
            file.write_bytes(data)
            files.append(file)
        for file in files:
            file.replace(dest/file.name)
            print("Installed", file.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--install", type=Path, required=True)
    args = parser.parse_args()
    try:
        install(args.folder, args.install)
    except (OSError, KeyError, IndexError, TypeError, ValueError, struct.error) as error:
        parser.error(str(error))
